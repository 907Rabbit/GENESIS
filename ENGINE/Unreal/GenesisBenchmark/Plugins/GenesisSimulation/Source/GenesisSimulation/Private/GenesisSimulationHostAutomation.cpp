#include "Misc/AutomationTest.h"
#include "GenesisSimulationHost.h"
#include "Engine/World.h"
#include "Engine/EngineBaseTypes.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGenesisSimulationHostVisualBinding, "Genesis.Simulation.HostVisualBinding", EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FGenesisSimulationHostVisualBinding::RunTest(const FString&)
{
    UWorld* TestWorld = UWorld::CreateWorld(EWorldType::Game, false);
    TestNotNull(TEXT("test world created"), TestWorld);
    if (!TestWorld) return false;
    AGenesisSimulationHost* Host = TestWorld->SpawnActor<AGenesisSimulationHost>();
    TestNotNull(TEXT("production host allocated"), Host);
    if (!Host) return false;
       Host->InitializeForAutomation();
    TestTrue(TEXT("initial authoritative tick"), Host->GetAuthoritativeTick() == 0);
    TestTrue(TEXT("logical advancement accepted"), Host->AdvanceLogicalMicroseconds(10000));
    TestTrue(TEXT("authoritative tick after 10ms"), Host->GetAuthoritativeTick() == 10);
    const FVector Proxy = Host->GetActualProxyLocation();
    TestTrue(TEXT("proxy displacement is one centimetre"), FMath::IsNearlyEqual(Proxy.X, 1.0, 0.001));
    TestTrue(TEXT("Chaos disabled"), Host->IsChaosSimulationDisabled());
    TestWorld->DestroyActor(Host);
    TestWorld->DestroyWorld(false);
    return true;
}
