#include "GenesisSimulationModule.h"
#include "Misc/ScopeLock.h"
#include "HAL/PlatformProcess.h"
#include "Logging/LogMacros.h"
#include "genesis/core.hpp"
#include "genesis/scheduler.hpp"

DEFINE_LOG_CATEGORY_STATIC(LogGenesisSimulation, Log, All);

void FGenesisSimulationModule::StartupModule()
{
    genesis::SimulationWorld world(0, 1000);
    genesis::scheduler::Scheduler scheduler(world, {1000, 8, 64});
    const auto result = scheduler.advance_elapsed(3000);
    UE_LOG(LogGenesisSimulation, Display, TEXT("GenesisSimulation startup: CORE bridge loaded; accepted=%d ticks=%llu world_tick=%llu"),
        result.accepted ? 1 : 0,
        static_cast<unsigned long long>(result.processed_ticks),
        static_cast<unsigned long long>(world.clock().tick()));
}

void FGenesisSimulationModule::ShutdownModule()
{
    UE_LOG(LogGenesisSimulation, Display, TEXT("GenesisSimulation shutdown: authoritative CORE bridge unloaded"));
}

IMPLEMENT_MODULE(FGenesisSimulationModule, GenesisSimulation)
