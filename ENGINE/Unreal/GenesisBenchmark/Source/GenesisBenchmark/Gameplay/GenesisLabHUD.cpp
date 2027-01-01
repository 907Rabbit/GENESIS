#include "GenesisLabHUD.h"
#include "GenesisLabGameMode.h"
#include "GenesisOpenWorldBuilder.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"

namespace
{
const TCHAR* HeadingCardinal(float YawDeg)
{
    float A = FMath::Fmod(YawDeg, 360.f);
    if (A < 0.f) A += 360.f;
    if (A < 22.5f || A >= 337.5f) return TEXT("E");
    if (A < 67.5f) return TEXT("SE");
    if (A < 112.5f) return TEXT("S");
    if (A < 157.5f) return TEXT("SW");
    if (A < 202.5f) return TEXT("W");
    if (A < 247.5f) return TEXT("NW");
    if (A < 292.5f) return TEXT("N");
    return TEXT("NE");
}
}

void AGenesisLabHUD::DrawHUD()
{
    Super::DrawHUD();
    if (!Canvas) return;
    const auto* Mode = GetWorld()->GetAuthGameMode<AGenesisLabGameMode>();
    if (!Mode) return;

    const float W = Canvas->ClipX, H = Canvas->ClipY;
    const float S = FMath::Min(W / 1280.f, H / 720.f);
    auto* Regular = GEngine->GetSmallFont();
    auto* Title = GEngine->GetMediumFont();
    const auto Gray = [](float Tone, float Alpha = 1.f) { return FLinearColor(Tone, Tone, Tone, Alpha); };
    const auto Text = [&](const FString& Line, float X, float Y, float Scale, float Tone, UFont* Font)
    {
        DrawText(Line, Gray(Tone), X, Y, Font, Scale * S, false);
    };
    const auto Ink = [&](float X, float Y, float Width, float Height, float Tone, float Alpha = 1.f)
    {
        DrawRect(Gray(Tone, Alpha), X, Y, Width * S, Height * S);
    };

    const APawn* Pawn = PlayerOwner ? PlayerOwner->GetPawn() : nullptr;
    const FVector PlayerPos = Pawn ? Pawn->GetActorLocation() : FVector::ZeroVector;
    const float PlayerYaw = PlayerOwner ? PlayerOwner->GetControlRotation().Yaw : 0.f;
    const FString Region = Mode->GetPlayerRegion(PlayerPos);
    const FString Nearest = Mode->GetNearestLandmark(PlayerPos);
    const bool bFieldBench = Mode->IsNearFieldPad(PlayerPos);

    const auto& Reading = Mode->Read();
    const bool bSelected = Reading.Entity && Reading.Entity == Mode->GetSelection();
    const float L = 28 * S, T = 27 * S;
    Ink(L, T, 355, 89, .015f, .94f);
    Ink(L, T, 3, 89, .77f);
    Text(TEXT("GENESIS / THE INFINITE ARCHIVE"), L + 15 * S, T + 11 * S, 1.03f, .88f, Regular);
    Text(Region, L + 15 * S, T + 31 * S, 1.08f, .97f, Title);
    Text(FString::Printf(TEXT("%s   /   TICK %llu   /   %.3f s"),
        !Mode->IsReady() ? TEXT("OFFLINE") : Mode->IsPaused() ? TEXT("PAUSED") : TEXT("RUNNING"),
        Reading.Tick, Reading.Seconds), L + 15 * S, T + 63 * S, 0.96f, .72f, Regular);

    // Top-center Open World Exploration, Biome, Waypoint & Atmosphere Telemetry strip
    const float CompW = 468.f;
    const float CompX = (W - CompW * S) * 0.5f;
    float NormYaw = FMath::Fmod(PlayerYaw, 360.f);
    if (NormYaw < 0.f) NormYaw += 360.f;
    const FIntPoint Chunk = Mode->GetCurrentChunkCoord();
    Ink(CompX, T, CompW, 92, .015f, .92f);
    Ink(CompX, T, CompW, 2, .68f);
    Text(FString::Printf(TEXT("HDG %s (%03.0f)  |  %s  |  X %+.0f Y %+.0f Z %+.1f m"),
        HeadingCardinal(NormYaw), NormYaw, *Mode->GetBiomeAt(PlayerPos), PlayerPos.X * 0.01, PlayerPos.Y * 0.01, PlayerPos.Z * 0.01),
        CompX + 12 * S, T + 8 * S, .88f, .94f, Regular);
    Text(FString::Printf(TEXT("WP [T]  %s"), *Mode->GetWaypointSummary(PlayerPos)),
        CompX + 12 * S, T + 28 * S, .88f, .84f, Regular);
    Text(FString::Printf(TEXT("ATMO [V] %s  |  GFX [F2] %s  |  SITES %d/%d"),
        *Mode->GetAtmosphereName(), *Mode->GetGraphicsPresetName(), Mode->GetDiscoveredSiteCount(), Mode->GetTotalSiteCount()),
        CompX + 12 * S, T + 48 * S, .85f, .74f, Regular);
    Text(FString::Printf(TEXT("CHUNK (%d,%d) %d/25 | LOGS %d/%d [J] | SPEC %d/%d [K] | %s"),
        Chunk.X, Chunk.Y, Mode->GetActiveChunkCount(), Mode->GetLoggedTerminalCount(), Mode->GetTotalTerminalCount(), Mode->GetCollectedSpecimenCount(), Mode->GetTotalSpecimenCount(), *Nearest),
        CompX + 12 * S, T + 68 * S, .80f, .62f, Regular);

    // CORE-005-V: route breadcrumb. A trail of achromatic markers runs from the player
    // toward the active waypoint so the route can be followed without opening the survey map.
    if (Mode->IsLocationOutdoors(PlayerPos) && PlayerOwner)
    {
        const FVector Wp = Mode->GetActiveWaypointLocation();
        const FVector From = PlayerPos + FVector(0.0, 0.0, 40.0);
        const FVector To(Wp.X, Wp.Y, Wp.Z + 40.0);
        if (FVector::Dist2D(From, To) > 600.0)
        {
            for (int32 Step = 1; Step <= 7; ++Step)
            {
                const double Alpha = 0.10 + (Step - 1) * 0.11;
                const FVector Mark = FMath::Lerp(From, To, Alpha);
                FVector2D Spot;
                if (PlayerOwner->ProjectWorldLocationToScreen(Mark, Spot) &&
                    Spot.X > 24 * S && Spot.X < W - 24 * S && Spot.Y > 110 * S && Spot.Y < H - 96 * S)
                {
                    const float Size = FMath::Lerp(7.f, 4.f, float(Step - 1) / 6.f);
                    Ink(Spot.X - Size * 0.5f * S, Spot.Y - Size * 0.5f * S, Size, Size, .90f, .82f);
                }
            }
        }
    }

    // Subtle achromatic 3D waypoint beacon when outdoors
    if (Mode->IsLocationOutdoors(PlayerPos) && PlayerOwner)
    {
        FVector2D WpSpot;
        if (PlayerOwner->ProjectWorldLocationToScreen(Mode->GetActiveWaypointLocation(), WpSpot) &&
            WpSpot.X > 36 * S && WpSpot.X < W - 36 * S && WpSpot.Y > 125 * S && WpSpot.Y < H - 100 * S)
        {
            Ink(WpSpot.X - 6 * S, WpSpot.Y - 6 * S, 12, 12, .05f, .75f);
            Ink(WpSpot.X - 4 * S, WpSpot.Y - 4 * S, 8, 2, .94f);
            Ink(WpSpot.X - 4 * S, WpSpot.Y + 2 * S, 8, 2, .94f);
        }
    }

    const float Bottom = H - 86 * S;
    Ink(L, Bottom, 1040, 59, .015f, .94f);
    Text(Mode->GetMessage(), L + 13 * S, Bottom + 8 * S, 1.f, .96f, Regular);
    Text(GenesisOpenWorld::GetVitalsSummary(), L + 620 * S, Bottom + 8 * S, .82f, .90f, Regular);
    if (PlayerOwner)
    {
        if (APawn* EnvPawn = PlayerOwner->GetPawn())
        {
            const FString Env = GenesisOpenWorld::GetEnvironmentSummary(EnvPawn->GetActorLocation());
            Ink(L, Bottom - 28 * S, 760, 24, .015f, .90f);
            Text(Env, L + 13 * S, Bottom - 24 * S, .82f, .92f, Regular);
            const FString Bench = GenesisOpenWorld::GetWorkbenchSummary(EnvPawn->GetActorLocation());
            if (!Bench.IsEmpty())
            {
                Ink(L, Bottom - 54 * S, 980, 24, .015f, .90f);
                Text(Bench, L + 13 * S, Bottom - 50 * S, .78f, .92f, Regular);
            }
        }
    }
    if (Mode->IsDiscoveryToastVisible() && !Mode->IsMenuOpen())
    {
        const float Tw = 620.f, Th = 46.f;
        const float Tx = (W - Tw * S) * 0.5f, Ty = 118.f * S;
        Ink(Tx, Ty, Tw, Th, .02f, .92f);
        Ink(Tx, Ty, Tw, 2, .92f);
        Text(Mode->GetDiscoveryToast(), Tx + 16 * S, Ty + 12 * S, .92f, .96f, Regular);
    }
    Text(TEXT("Q Spawn   M Mass   E/R2 Select   F/R1 Impulse   P/Start Pause   [L] Sun Cycle   [B] Progress   Esc/Select Controls"),
        L + 13 * S, Bottom + 34 * S, .87f, .72f, Regular);

    const float Right = W - 333 * S;
    Ink(Right, T, 305, bSelected ? 174 : 110, .015f, .94f);
    Ink(Right, T, 305, 2, .72f);
    Text(bSelected
            ? (bFieldBench ? TEXT("FIELD PAD 02 MEASUREMENTS") : TEXT("BODY MEASUREMENTS"))
            : (bFieldBench ? TEXT("FIELD PAD 02 / OUTDOOR RAIL") : TEXT("EQUAL IMPULSE TRIAL")),
        Right + 13 * S, T + 12 * S, 1.00f, .9f, Regular);
    if (bSelected)
    {
        Text(FString::Printf(TEXT("Entity   %llu"), Reading.Entity), Right + 13 * S, T + 38 * S, 1.f, .8f, Regular);
        Text(FString::Printf(TEXT("Mass     %.2f kg"), Reading.Mass), Right + 13 * S, T + 62 * S, 1.f, .8f, Regular);
        const auto VectorText = [](const TCHAR* Name, const FVector& V, const TCHAR* Units)
        {
            return FString::Printf(TEXT("%s   %+.3f  %+.3f  %+.3f  %s"), Name, V.X, V.Y, V.Z, Units);
        };
        Text(VectorText(TEXT("Pos"), Reading.PositionMetres, TEXT("m")), Right + 13 * S, T + 88 * S, 1.f, .96f, Regular);
        Text(VectorText(TEXT("Vel"), Reading.VelocityMetresPerSecond, TEXT("m/s")), Right + 13 * S, T + 114 * S, 1.f, .96f, Regular);
        Text(FString::Printf(TEXT("Rail displacement  %.3f m"), Reading.PositionMetres.X - 1.8),
            Right + 13 * S, T + 142 * S, .95f, .68f, Regular);
        const FVector TargetWorld = bFieldBench ? Mode->GetFieldProxyLocation() : (Reading.PositionMetres * 100.0);
        FVector2D Spot;
        if (PlayerOwner && PlayerOwner->ProjectWorldLocationToScreen(TargetWorld, Spot) &&
            Spot.X > 24*S && Spot.X < W - 24*S && Spot.Y > 24*S && Spot.Y < H - 24*S)
        {
            Ink(Spot.X - 20*S, Spot.Y - 20*S, 10, 2, .96f);
            Ink(Spot.X - 20*S, Spot.Y - 20*S, 2, 10, .96f);
            Ink(Spot.X + 10*S, Spot.Y + 18*S, 10, 2, .96f);
            Ink(Spot.X + 18*S, Spot.Y + 10*S, 2, 10, .96f);
        }
    }
    else
    {
        Text(FString::Printf(TEXT("Next sample   %.0f kg"), Mode->GetSpawnMass()), Right + 13 * S, T + 38 * S, 1.15f, .97f, Regular);
        Text(bFieldBench ? TEXT("Outdoor pad synced to GENESIS CORE.") : TEXT("Run 1 kg, then 2 kg. Compare +X velocity."),
            Right + 13 * S, T + 70 * S, .95f, .74f, Regular);
    }

    const float MidX = W * .5f, MidY = H * .5f;
    Ink(MidX - 7*S, MidY - S, 14, 2, .02f);
    Ink(MidX - S, MidY - 7*S, 2, 14, .02f);
    Ink(MidX - 4*S, MidY, 8, 1, .92f);
    Ink(MidX, MidY - 4*S, 1, 8, .92f);
    // In-World Graphite Tactical Survey Map Overlay [G]
    // CORE-005-P: Compact Top-Center Compass Bearing & Waypoint Elevation Delta (dZ) Strip
    if (!Mode->IsMenuOpen() && PlayerOwner && PlayerOwner->GetPawn())
    {
        const FVector PLoc = PlayerOwner->GetPawn()->GetActorLocation();
        const FVector WLoc = Mode->GetActiveWaypointLocation();
        const float YawDeg = FRotator::ClampAxis(PlayerOwner->GetControlRotation().Yaw);
        static const TCHAR* Card[] = { TEXT("E"), TEXT("SE"), TEXT("S"), TEXT("SW"), TEXT("W"), TEXT("NW"), TEXT("N"), TEXT("NE") };
        const int32 CIdx = FMath::RoundToInt(YawDeg / 45.f) % 8;
        const double DistM = FVector2D::Distance(FVector2D(PLoc.X, PLoc.Y), FVector2D(WLoc.X, WLoc.Y)) * 0.01;
        const double DeltaZM = (WLoc.Z - PLoc.Z) * 0.01;
        const float Bw = 980.f, Bh = 26.f;
        const float Bx = (W - Bw * S) * 0.5f, By = 12.f * S;
        Ink(Bx, By, Bw, Bh, .03f, .82f);
        Ink(Bx, By, Bw, 2.f, .78f);
        Text(FString::Printf(TEXT("HDG %03d (%s) | ALT %+.1fm | WP %d/%d: %.0fm | dZ %+.1fm | %s"),
            FMath::RoundToInt(YawDeg), Card[CIdx], PLoc.Z * 0.01, Mode->GetActiveWaypointIndex() + 1, Mode->GetTotalSiteCount(), DistM, DeltaZM,
            *GenesisOpenWorld::GetNearestUnsurveyedSummary(PLoc)),
            Bx + 14.f * S, By + 5.f * S, .72f, .92f, Regular);
    }

        if (Mode->IsSurveyMapOpen() && !Mode->IsMenuOpen())
    {
        const float Mw = 620.f, Mh = 410.f;
        const float Mx = (W - Mw * S) * 0.5f;
        const float My = (H - Mh * S) * 0.5f + 16.f * S;
        Ink(Mx, My, Mw, Mh, .02f, .93f);
        Ink(Mx, My, Mw, 2, .85f);
        Ink(Mx, My + (Mh - 2) * S, Mw, 2, .50f);
        Text(FString::Printf(TEXT("GENESIS SURVEY MAP  |  SITES %d/%d  |  [G] CLOSE  [T] WAYPOINT  [ENTER] FAST TRAVEL"),
            Mode->GetDiscoveredSiteCount(), Mode->GetTotalSiteCount()),
            Mx + 14 * S, My + 10 * S, .92f, .95f, Regular);

        // Map plot bounds: X in [-48000, +20000], Y in [-18000, +24000]
        const float Px = Mx + 20 * S, Py = My + 38 * S, Pw = (Mw - 40) * S, Ph = (Mh - 74) * S;
        Ink(Px, Py, Mw - 40, Mh - 74, .06f, .95f);
        // Subtle architectural grid lines
        for (int32 G = 1; G < 6; ++G)
        {
            Ink(Px + Pw * (G / 6.f), Py, 1, Mh - 74, .22f);
            Ink(Px, Py + Ph * (G / 6.f), Mw - 40, 1, .22f);
        }
        // Biome labels
        Text(TEXT("FRACTURED BADLANDS"), Px + 12 * S, Py + 10 * S, .74f, .45f, Regular);
        Text(TEXT("GRAPHITE BASIN"), Px + Pw * 0.56f, Py + 10 * S, .74f, .45f, Regular);
        Text(TEXT("RIFT CANYON"), Px + Pw * 0.80f, Py + 10 * S, .74f, .45f, Regular);

        auto ProjectMap = [&](double Wx, double Wy) -> FVector2D
        {
            const float Nx = FMath::Clamp(float((Wx - (-48000.0)) / (20000.0 - (-48000.0))), 0.03f, 0.97f);
            const float Ny = FMath::Clamp(float(1.0 - (Wy - (-18000.0)) / (36000.0 - (-18000.0))), 0.05f, 0.95f);
            return FVector2D(Px + Nx * Pw, Py + Ny * Ph);
        };

        // Draw connected transit route segments on architectural map
        auto DrawRoute = [&](int32 A, int32 B)
        {
            const FVector La = Mode->GetSiteLocation(A), Lb = Mode->GetSiteLocation(B);
            const FVector2D Pa = ProjectMap(La.X, La.Y), Pb = ProjectMap(Lb.X, Lb.Y);
            DrawLine(Pa.X, Pa.Y, Pb.X, Pb.Y, FLinearColor(.42f, .42f, .42f, .75f), 1.5f);
        };
        if (Mode->GetTotalSiteCount() >= 10)
        {
            DrawRoute(0, 1); DrawRoute(1, 5);
            DrawRoute(0, 7);
            DrawRoute(0, 2); DrawRoute(2, 4); DrawRoute(4, 9);
            DrawRoute(0, 3);
            if (Mode->GetTotalSiteCount() >= 11) DrawRoute(4, 10);
            if (Mode->GetTotalSiteCount() >= 12) DrawRoute(7, 11);
            if (Mode->GetTotalSiteCount() >= 13) DrawRoute(10, 12);
            if (Mode->GetTotalSiteCount() >= 14) DrawRoute(0, 13);
            if (Mode->GetTotalSiteCount() >= 15) DrawRoute(6, 14);
            if (Mode->GetTotalSiteCount() >= 16) DrawRoute(11, 15);
            if (Mode->GetTotalSiteCount() >= 17) DrawRoute(8, 16);
            if (Mode->GetTotalSiteCount() >= 18) DrawRoute(14, 17);
            if (Mode->GetTotalSiteCount() >= 19) DrawRoute(6, 18);
            if (Mode->GetTotalSiteCount() >= 20) DrawRoute(12, 19);
            if (Mode->GetTotalSiteCount() >= 21) DrawRoute(9, 20);
        }
        const int32 TotalSites = Mode->GetTotalSiteCount();
        const int32 WpIdx = Mode->GetActiveWaypointIndex();
        for (int32 i = 0; i < TotalSites; ++i)
        {
            const FVector Loc = Mode->GetSiteLocation(i);
            const FVector2D Pt = ProjectMap(Loc.X, Loc.Y);
            const bool bFound = Mode->IsSiteDiscovered(i);
            if (i == WpIdx) Ink(Pt.X - 8 * S, Pt.Y - 8 * S, 16, 16, .88f, .35f);
            Ink(Pt.X - 4 * S, Pt.Y - 4 * S, 8, 8, bFound ? .96f : .42f);
            Text(Mode->GetSiteName(i), Pt.X + 7 * S, Pt.Y - 6 * S, .70f, bFound ? .92f : .58f, Regular);
        }

        // Player live marker
        const FVector2D PlPt = ProjectMap(PlayerPos.X, PlayerPos.Y);
        Ink(PlPt.X - 5 * S, PlPt.Y - 5 * S, 10, 10, 1.f);
        Ink(PlPt.X - 2 * S, PlPt.Y - 2 * S, 4, 4, .05f);
        Text(FString::Printf(TEXT("YOU (%+.0f m, %+.0f m)  BIOME: %s"),
            PlayerPos.X * 0.01, PlayerPos.Y * 0.01, *Mode->GetBiomeAt(PlayerPos)),
            Mx + 14 * S, My + (Mh - 24) * S, .82f, .86f, Regular);
    }

    // Graphite Scientific Survey Terminal Lore Card [J]
    if (Mode->IsSurveyLogOpen() && !Mode->IsMenuOpen())
    {
        const float Lw = 620.f, Lh = 104.f;
        const float Lx = (W - Lw * S) * 0.5f;
        const float Ly = H - 196.f * S;
        Ink(Lx, Ly, Lw, Lh, .02f, .94f);
        Ink(Lx, Ly, Lw, 2, .90f);
        Text(FString::Printf(TEXT("%s   |   LOGS %d/%d   |   [J] CLOSE"),
            *Mode->GetActiveSurveyLogTitle(), Mode->GetLoggedTerminalCount(), Mode->GetTotalTerminalCount()),
            Lx + 14 * S, Ly + 12 * S, .90f, .96f, Regular);
        Text(Mode->GetActiveSurveyLogBody(), Lx + 14 * S, Ly + 40 * S, .84f, .82f, Regular);
        Text(TEXT("AUTHORITATIVE ARCHIVE RECORD  /  GENESIS CORE-005"),
            Lx + 14 * S, Ly + 74 * S, .76f, .58f, Regular);
    }

    // Graphite Specimen Catalog Overlay [C]
    if (Mode->IsSpecimenCatalogOpen() && !Mode->IsMenuOpen())
    {
        const float Cw = 640.f, Ch = 300.f;
        const float Cx = (W - Cw * S) * 0.5f, Cy = (H - Ch * S) * 0.5f;
        Ink(Cx, Cy, Cw, Ch, .02f, .94f);
        Ink(Cx, Cy, Cw, 2, .90f);
        Text(FString::Printf(TEXT("SPECIMEN CATALOG   |   %d/%d COLLECTED   |   %d MEASURED (CORE)   |   [C] CLOSE"),
            Mode->GetCollectedSpecimenCount(), Mode->GetTotalSpecimenCount(), Mode->GetMeasuredSpecimenCount()),
            Cx + 16 * S, Cy + 14 * S, .86f, .96f, Regular);
        for (int32 i = 0; i < Mode->GetTotalSpecimenCount(); ++i)
        {
            const bool bCol = GenesisOpenWorld::IsSpecimenCollected(i);
            const bool bMeas = GenesisOpenWorld::IsSpecimenMeasured(i);
            const FString Status = bMeas ? TEXT("MEASURED ON CORE RAIL") : (bCol ? TEXT("COLLECTED") : TEXT("UNCOLLECTED"));
            Text(FString::Printf(TEXT("%02d. %-24s  |  %.0f kg  |  %s"),
                i + 1, *GenesisOpenWorld::GetSpecimenNameByIndex(i), GenesisOpenWorld::GetSpecimenMassByIndex(i), *Status),
                Cx + 20 * S, Cy + (54.f + i * 34.f) * S, .82f, bMeas ? .96f : (bCol ? .78f : .48f), Regular);
        }
        Text(GenesisOpenWorld::GetNearestUncollectedSpecimenSummary(PlayerPos),
            Cx + 16 * S, Cy + (Ch - 28.f) * S, .74f, .86f, Regular);
    }

    // CORE-005-T: Survey progress summary [B]
    if (Mode->IsSurveyProgressOpen() && !Mode->IsMenuOpen())
    {
        const float Pw = 1100.f, Ph = 560.f;
        const float Px = (W - Pw * S) * 0.5f, Py = (H - Ph * S) * 0.5f;
        Ink(Px, Py, Pw, Ph, .02f, .94f);
        Ink(Px, Py, Pw, 2, .90f);
        const int32 Sites = Mode->GetDiscoveredSiteCount();
        const int32 SiteTotal = Mode->GetTotalSiteCount();
        const int32 Specs = Mode->GetCollectedSpecimenCount();
        const int32 SpecTotal = Mode->GetTotalSpecimenCount();
        const bool bComplete = Sites == SiteTotal && Specs == SpecTotal && SiteTotal > 0;
        Text(FString::Printf(TEXT("SURVEY PROGRESS   |   SITES %d/%d   |   SPECIMENS %d/%d   |   MEASURED %d   |   [B] CLOSE"),
            Sites, SiteTotal, Specs, SpecTotal, Mode->GetMeasuredSpecimenCount()),
            Px + 16 * S, Py + 12 * S, .82f, .96f, Regular);
        Text(bComplete ? TEXT("SURVEY COMPLETE") : TEXT("SURVEY IN PROGRESS"),
            Px + 16 * S, Py + 36 * S, .78f, bComplete ? .96f : .70f, Regular);
        // CORE-005-W: nearest unsurveyed site on the existing [B] survey progress summary
        Text(GenesisOpenWorld::GetNearestUnsurveyedSummary(PlayerPos),
            Px + 280 * S, Py + 36 * S, .74f, .86f, Regular);
        for (int32 i = 0; i < SiteTotal; ++i)
        {
            const bool bFound = Mode->IsSiteDiscovered(i);
            const int32 Col = i / 10;
            const int32 Row = i % 10;
            Text(FString::Printf(TEXT("%02d  %-32s  %s"), i + 1, *Mode->GetSiteName(i), bFound ? TEXT("SURVEYED") : TEXT("UNSURVEYED")),
                Px + (18.f + Col * 370.f) * S, Py + (68.f + Row * 28.f) * S, .68f, bFound ? .92f : .46f, Regular);
        }
        Text(GenesisOpenWorld::GetNearestUncollectedSpecimenSummary(PlayerPos), Px + 16 * S, Py + (Ph - 52.f) * S, .70f, .82f, Regular);
        Text(FString::Printf(TEXT("Specimens collected %d/%d. Open the catalog with [C]."), Specs, SpecTotal),
            Px + 16 * S, Py + (Ph - 28.f) * S, .72f, .64f, Regular);
        // CORE-006-A: minimal resource count on the existing [B] survey progress summary.
        Text(Mode->GetResourceCountSummary(), Px + 520 * S, Py + (Ph - 28.f) * S, .62f, .78f, Regular);
    }


    // CORE-006-B: grayscale resource inventory. Research specimen status is shown separately and is not inventory mass.
    if (Mode->IsInventoryOpen() && !Mode->IsMenuOpen())
    {
        const float Iw = 860.f, Ih = 430.f;
        const float Ix = (W - Iw * S) * 0.5f, Iy = (H - Ih * S) * 0.5f;
        Ink(Ix, Iy, Iw, Ih, .02f, .94f);
        Ink(Ix, Iy, Iw, 2, .90f);
        Text(TEXT("INVENTORY   |   STACKED RESOURCES   |   [I] CLOSE"), Ix + 18 * S, Iy + 14 * S, .88f, .96f, Regular);
        Text(TEXT("STACK                 COUNT    UNIT KG    STACK KG"), Ix + 18 * S, Iy + 58 * S, .72f, .70f, Regular);
        const int32 Selected = GenesisOpenWorld::GetSelectedInventoryKind();
        for (int32 Kind = 0; Kind < GenesisOpenWorld::GetInventoryResourceKindCount(); ++Kind)
        {
            const int32 Count = GenesisOpenWorld::GetInventoryCount(Kind);
            const double Unit = GenesisOpenWorld::GetResourceUnitMassKg(Kind);
            const bool bSel = Kind == Selected;
            Text(FString::Printf(TEXT("%s  %-16s   %5d    %6.1f    %7.1f"),
                bSel ? TEXT(">") : TEXT(" "),
                GenesisOpenWorld::GetInventoryResourceName(Kind),
                Count, Unit, Unit * Count),
                Ix + 18 * S, Iy + (92.f + Kind * 34.f) * S, .78f, bSel ? .98f : .78f, Regular);
        }
        Text(FString::Printf(TEXT("CARRYING MASS   %.1f / %.1f KG"),
            GenesisOpenWorld::GetCarriedResourceMassKg(), GenesisOpenWorld::GetCarryCapacityKg()),
            Ix + 18 * S, Iy + 210 * S, .80f, .94f, Regular);
        Text(FString::Printf(TEXT("DROPPED PILES   %d      SCRAP %d    STONE %d    ENERGY CELLS %d"),
            GenesisOpenWorld::GetDroppedPileCount(),
            GenesisOpenWorld::GetDroppedResourceCount(0),
            GenesisOpenWorld::GetDroppedResourceCount(1),
            GenesisOpenWorld::GetDroppedResourceCount(2)),
            Ix + 18 * S, Iy + 246 * S, .72f, .80f, Regular);
        Text(TEXT("[Y] SELECT STACK    [O] DROP ONE OF SELECTED    [K] RECOVER NEARBY DROP"),
            Ix + 18 * S, Iy + 282 * S, .70f, .74f, Regular);
        Ink(Ix + 18 * S, Iy + 322 * S, Iw - 36.f, 1, .55f);
        Text(TEXT("RESEARCH SPECIMENS  (separate from inventory)"), Ix + 18 * S, Iy + 338 * S, .74f, .88f, Regular);
        Text(FString::Printf(TEXT("COLLECTED %d/%d     MEASURED %d     CARRIED %s"),
            Mode->GetCollectedSpecimenCount(), Mode->GetTotalSpecimenCount(), Mode->GetMeasuredSpecimenCount(),
            *Mode->GetCarriedSpecimenName()),
            Ix + 18 * S, Iy + 370 * S, .72f, .76f, Regular);
    }

    // Graphite Controls Reference Overlay [F1]
    if (Mode->IsControlsHelpOpen() && !Mode->IsMenuOpen())
    {
        const float Hw = 980.f, Hh = 348.f;
        const float Hx = (W - Hw * S) * 0.5f, Hy = (H - Hh * S) * 0.5f;
        Ink(Hx, Hy, Hw, Hh, .02f, .94f);
        Ink(Hx, Hy, Hw, 2, .90f);
        Text(TEXT("GENESIS CONTROLS REFERENCE   |   [F1] CLOSE"), Hx + 16 * S, Hy + 14 * S, .88f, .96f, Regular);
        const TCHAR* HelpLines[] = {
            TEXT("MOVE / LOOK        : WASD + Mouse (or DualShock 3 Left/Right Stick)"),
            TEXT("LAB PHYSICS (CORE) : [1] Spawn/Remove  [2] Mass 1/2kg  [3] Impulse  [4] Save/Restore"),
            TEXT("SIM TIME CONTROL   : [Space] Play/Pause  [P] Step Tick  [R] Reset"),
            TEXT("OPEN WORLD NAV     : [T/Tab] Waypoint  [U] Next Undiscovered  [G] Survey Map  [Enter/H] Fast Travel"),
            TEXT("FIELD RESEARCH     : [J] Survey Log  [K] Collect/Load Specimen or Resource  [C] Catalog  [B] Survey Progress"),
            TEXT("INVENTORY          : [I] Inventory  [Y] Select/Recipe  [O] Drop One  [K] Recover or Workbench"),
            TEXT("VISUALS & SAVE     : [V] Atmosphere  [L] Sun Cycle  [F2] Perf/Quality  [F3] Survival Mode  [F6/F7] Save/Load"),
            TEXT("MENU / HELP        : [Esc] Pause Menu  [F1] Controls Reference"),
        };
        for (int32 i = 0; i < UE_ARRAY_COUNT(HelpLines); ++i)
            Text(HelpLines[i], Hx + 20 * S, Hy + (54.f + i * 34.f) * S, .80f, .86f, Regular);
    }

        if (!Mode->IsMenuOpen()) return;

    Ink(0, 0, W/S, H/S, .01f, .70f);
    const float X = MidX - 265*S, Y = MidY - 250*S;
    Ink(X, Y, 530, 500, .025f);
    Ink(X, Y, 530, 3, .86f);
    Text(TEXT("GENESIS Paused"), X + 24*S, Y + 20*S, 1.45f, .97f, Title);
    const TCHAR* Lines[] = {
        TEXT("Esc / Select   Return to world"),
        TEXT("WASD or left stick   Walk     Mouse or right stick   Look"),
        TEXT("Shift / L1   Sprint     Space / Cross   Jump"),
        TEXT("West Portal   Open World (chunk-streamed terrain >400 m)"),
        TEXT("Landmarks   Monoliths, Ridge, Archive Vault, Field Pad 02"),
        TEXT("Q / Square   Spawn     M / Triangle   Change sample mass"),
        TEXT("F / R1   Apply 1 N s     E / R2   Select     Circle   Clear"),
        TEXT("Delete / L2   Remove     P / Start   Pause or run"),
        TEXT("N / D-pad right   Advance one tick     F5/F9   Save/Restore"),
        TEXT("R / D-pad left   Reset and return to Lab 01 entry"),
        TEXT("Cross, while this menu is open, exits GENESIS")
    };
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(Lines); ++Index)
        Text(Lines[Index], X + 24*S, Y + (72 + Index*28)*S, 1.00f, .82f, Regular);
    Text(FString::Printf(TEXT("[ / ] or D-pad up/down   Look sensitivity   %.2fx"), Mode->GetSensitivity()),
        X + 24*S, Y + 432*S, .92f, .97f, Regular);
}
