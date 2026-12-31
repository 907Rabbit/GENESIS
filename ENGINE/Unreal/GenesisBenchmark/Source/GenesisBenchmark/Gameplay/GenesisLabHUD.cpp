#include "GenesisLabHUD.h"
#include "GenesisLabGameMode.h"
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

    // Top-center Open World Exploration Telemetry strip
    const float CompW = 420.f;
    const float CompX = (W - CompW * S) * 0.5f;
    float NormYaw = FMath::Fmod(PlayerYaw, 360.f);
    if (NormYaw < 0.f) NormYaw += 360.f;
    Ink(CompX, T, CompW, 56, .015f, .92f);
    Ink(CompX, T, CompW, 2, .68f);
    Text(FString::Printf(TEXT("HDG %s (%03.0f)   |   X %+.1f m   Y %+.1f m   ELV %+.1f m"),
        HeadingCardinal(NormYaw), NormYaw, PlayerPos.X * 0.01, PlayerPos.Y * 0.01, PlayerPos.Z * 0.01),
        CompX + 12 * S, T + 10 * S, .93f, .94f, Regular);
    Text(FString::Printf(TEXT("NEAREST   %s"), *Nearest),
        CompX + 12 * S, T + 32 * S, .90f, .74f, Regular);

    const float Bottom = H - 86 * S;
    Ink(L, Bottom, 1020, 59, .015f, .94f);
    Text(Mode->GetMessage(), L + 13 * S, Bottom + 8 * S, 1.f, .96f, Regular);
    Text(TEXT("Q Spawn   M Mass   E/R2 Select   F/R1 Impulse   P/Start Pause   West Portal -> Open World   Esc/Select Controls"),
        L + 13 * S, Bottom + 34 * S, .88f, .72f, Regular);

    const float Right = W - 333 * S;
    Ink(Right, T, 305, bSelected ? 174 : 110, .015f, .94f);
    Ink(Right, T, 305, 2, .72f);
    Text(bSelected ? TEXT("BODY MEASUREMENTS") : TEXT("EQUAL IMPULSE TRIAL"),
        Right + 13 * S, T + 12 * S, 1.02f, .9f, Regular);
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
        FVector2D Spot;
        if (PlayerOwner && PlayerOwner->ProjectWorldLocationToScreen(Reading.PositionMetres * 100.0, Spot) &&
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
        Text(TEXT("Run 1 kg, then 2 kg. Compare +X velocity."), Right + 13 * S, T + 70 * S, .98f, .74f, Regular);
    }

    const float MidX = W * .5f, MidY = H * .5f;
    Ink(MidX - 7*S, MidY - S, 14, 2, .02f);
    Ink(MidX - S, MidY - 7*S, 2, 14, .02f);
    Ink(MidX - 4*S, MidY, 8, 1, .92f);
    Ink(MidX, MidY - 4*S, 1, 8, .92f);
    if (!Mode->IsMenuOpen()) return;

    Ink(0, 0, W/S, H/S, .01f, .70f);
    const float X = MidX - 260*S, Y = MidY - 245*S;
    Ink(X, Y, 520, 490, .025f);
    Ink(X, Y, 520, 3, .86f);
    Text(TEXT("GENESIS Paused"), X + 24*S, Y + 20*S, 1.45f, .97f, Title);
    const TCHAR* Lines[] = {
        TEXT("Esc / Select   Return to world"),
        TEXT("WASD or left stick   Walk     Mouse or right stick   Look"),
        TEXT("Shift / L1   Sprint     Space / Cross   Jump"),
        TEXT("West Portal   Exit Lab 01 into the Graphite Open World"),
        TEXT("Q / Square   Spawn     M / Triangle   Change sample mass"),
        TEXT("F / R1   Apply 1 N s     E / R2   Select     Circle   Clear"),
        TEXT("Delete / L2   Remove     P / Start   Pause or run"),
        TEXT("N / D-pad right   Advance one tick"),
        TEXT("F5 / L3   Save     F9 / R3   Restore"),
        TEXT("R / D-pad left   Reset and return to Lab 01 entry"),
        TEXT("Cross, while this menu is open, exits GENESIS")
    };
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(Lines); ++Index)
        Text(Lines[Index], X + 24*S, Y + (72 + Index*28)*S, 1.01f, .82f, Regular);
    Text(FString::Printf(TEXT("[ / ] or D-pad up/down   Look sensitivity   %.2fx"), Mode->GetSensitivity()),
        X + 24*S, Y + 426*S, .92f, .97f, Regular);
}
