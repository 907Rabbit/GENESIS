#include "GenesisBenchmarkHUD.h"
#include "Misc/Parse.h"

void AGenesisBenchmarkHUD::DrawHUD()
{
    Super::DrawHUD();

    if (!Canvas)
    {
        return;
    }

    // Screen-space diagnostic is deliberately achromatic so HUD compliance can
    // be checked in the same lossless capture as the world materials.
    const bool bGraphite = FParse::Param(FCommandLine::Get(), TEXT("GN001Graphite"));
    DrawRect(FLinearColor(0.18f, 0.18f, 0.18f, 1.f), 32.f, 32.f, 420.f, 190.f);
    DrawText(TEXT("GN001 GRAPHITE MATERIAL DIAGNOSTIC"), FLinearColor::White, 56.f, 58.f, nullptr, 1.3f, false);
    DrawText(TEXT("If this panel is visible, the viewport is presenting."), FLinearColor(0.82f, 0.82f, 0.82f, 1.f), 56.f, 102.f, nullptr, 0.9f, false);
    DrawText(bGraphite ? TEXT("Graphite material: ACTIVE") : TEXT("Graphite material: BYPASS"), FLinearColor(0.88f, 0.88f, 0.88f, 1.f), 56.f, 140.f, nullptr, 0.9f, false);
}
