#include "GenesisSimulationHost.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "genesis/core.hpp"
#include "genesis/scheduler.hpp"
#include <limits>
#include <cmath>
#include <charconv>
#include <stdexcept>
#include <sstream>

#if WITH_DEV_AUTOMATION_TESTS
TFunction<void(bool)> AGenesisSimulationHost::AutomationAdvanceObserver;
#endif

struct AGenesisSimulationHost::FState
{
    TUniquePtr<genesis::SimulationWorld> World;
    TUniquePtr<genesis::scheduler::Scheduler> Scheduler;
    genesis::EntityId Entity = genesis::invalid_entity_id;
    uint64 ControlledLease = 0;
    EAdvancementMode Mode = EAdvancementMode::Realtime;
    bool bLab = false;
};

namespace
{
constexpr uint64 LabInterval = 1000;
constexpr genesis::scheduler::SchedulerConfig LabScheduler{LabInterval, 64, 64};
constexpr genesis::Vec3 LabOrigin{1.8, 1.8, 1.15};
constexpr genesis::Vec3 LabStop{11.6, 1.8, 1.15};

genesis::PhysicalSimulationConfig LabPhysics()
{
    genesis::PhysicalSimulationConfig Config;
    Config.fixed_interval_seconds = .001;
    Config.gravity = {0, 0, 0};
    Config.floor_collision = false;
    return Config;
}

genesis::CollisionQueryConfiguration LabCollision()
{
    genesis::CollisionQueryConfiguration Config;
    Config.enabled = true;
    return Config;
}

genesis::PairResponseConfiguration LabResponse()
{
    genesis::PairResponseConfiguration Config;
    Config.enabled = true;
    return Config;
}

genesis::CollisionShape LabShape(bool bStop)
{
    genesis::CollisionShape Shape;
    if (bStop)
    {
        Shape.type = genesis::ColliderShapeType::Aabb;
        Shape.half_extents = {0.1, 0.55, 0.35};
    }
    else Shape.radius = 0.25;
    return Shape;
}

genesis::PhysicalState LabPhysical(double Mass)
{
    genesis::PhysicalState Physical;
    Physical.mass = Mass;
    if (Mass == 0.0) Physical.body_type = genesis::BodyType::Static;
    return Physical;
}

bool ValidLabMass(double Mass) { return Mass == 1.0 || Mass == 2.0; }
}

// Commands are staged against a private world. The gameplay owner never queues
// scheduler work; at a command boundary rebind to the new sequence watermark.
struct AGenesisSimulationHost::FLabEdit
{
    explicit FLabEdit(TUniquePtr<genesis::SimulationWorld> InWorld) : World(MoveTemp(InWorld))
    {
        const auto Canonical = World->canonical_state();
        constexpr std::string_view Key = "SEQUENCE ";
        const auto Start = Canonical.find(Key);
        if (Start == std::string::npos) throw std::invalid_argument("missing sequence");
        const char* First = Canonical.data() + Start + Key.size();
        const char* Last = Canonical.data() + Canonical.size();
        const auto Parsed = std::from_chars(First, Last, Sequence);
        if (Parsed.ec != std::errc{} || Parsed.ptr == Last || *Parsed.ptr != '\n')
            throw std::invalid_argument("invalid sequence");
    }

    genesis::CommandResult Apply(genesis::CommandPayload Payload)
    {
        if (Sequence >= MAX_uint64 - 1) throw std::overflow_error("command sequence exhausted");
        auto Result = World->apply({++Sequence, std::move(Payload)});
        if (!Result.accepted) throw std::invalid_argument(Result.message);
        return Result;
    }

    genesis::EntityId CreateBody(bool bStop, double Mass)
    {
        const auto Id = Apply(genesis::CreateEntityCommand{}).created_entity;
        Apply(genesis::RegisterComponentCommand{Id, genesis::ComponentType::Transform});
        Apply(genesis::RegisterComponentCommand{Id, genesis::ComponentType::Physical});
        genesis::Transform Transform;
        Transform.position = bStop ? LabStop : LabOrigin;
        Apply(genesis::UpdateTransformCommand{Id, Transform});
        Apply(genesis::UpdatePhysicalCommand{Id, LabPhysical(Mass)});
        Apply(genesis::RegisterComponentCommand{Id, genesis::ComponentType::Collider});
        Apply(genesis::UpdateColliderCommand{Id, LabShape(bStop)});
        return Id;
    }

    void Commit(FState& Live, genesis::EntityId Id)
    {
        auto Scheduler = MakeUnique<genesis::scheduler::Scheduler>(*World, LabScheduler);
        Live.Scheduler.Reset();
        Live.World = MoveTemp(World);
        Live.Scheduler = MoveTemp(Scheduler);
        Live.Entity = Id;
    }

    TUniquePtr<genesis::SimulationWorld> World;
    uint64 Sequence = 0;
};

bool AGenesisSimulationHost::OwnsLab(uint64 Lease) const
{
    return IsInGameThread() && State && State->bLab && Lease && State->ControlledLease == Lease;
}

bool AGenesisSimulationHost::ConfigureLab(uint64 Lease)
{
    if (!IsInGameThread() || !State || !Lease || State->ControlledLease != Lease || State->bLab) return false;
    auto* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    if (!Sphere) return false;
    try
    {
        FLabEdit Edit(MakeUnique<genesis::SimulationWorld>(0, LabInterval));
        Edit.Apply(genesis::ConfigurePhysicsCommand{LabPhysics(), true});
        Edit.Apply(genesis::ConfigureCollisionCommand{LabCollision()});
        Edit.Apply(genesis::ConfigurePairResponseCommand{LabResponse()});
        Edit.CreateBody(true, 0.0);
        Edit.Commit(*State, genesis::invalid_entity_id);
    }
    catch (const std::exception& Error)
    {
        UE_LOG(LogTemp, Warning, TEXT("Lab configuration rejected: %hs"), Error.what());
        return false;
    }
    State->bLab = true;
    SetActorTickEnabled(false);
    SimulationProxy->SetStaticMesh(Sphere);
    SimulationProxy->SetWorldScale3D(FVector(.5));
    SimulationProxy->SetCollisionResponseToAllChannels(ECR_Ignore);
    SimulationProxy->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
    PublishAuthoritativeState();
    return true;
}

bool AGenesisSimulationHost::SpawnLabBody(uint64 Lease, double Mass)
{
    if (!OwnsLab(Lease) || State->Entity != genesis::invalid_entity_id || !ValidLabMass(Mass)) return false;
    try
    {
        FLabEdit Edit(MakeUnique<genesis::SimulationWorld>(*State->World));
        const auto Id = Edit.CreateBody(false, Mass);
        Edit.Commit(*State, Id);
    }
    catch (const std::exception& Error)
    {
        UE_LOG(LogTemp, Warning, TEXT("Lab spawn rejected: %hs"), Error.what());
        return false;
    }
    PublishAuthoritativeState();
    return true;
}

bool AGenesisSimulationHost::ImpulseLabBody(uint64 Lease, uint64 Entity)
{
    if (!OwnsLab(Lease) || Entity == genesis::invalid_entity_id || Entity != State->Entity) return false;
    const auto* Transform = State->World->transform(Entity);
    const auto* Physical = State->World->physical(Entity);
    if (!Transform || !Physical || Transform->position.x >= 11.2 || Physical->velocity.x >= 1.5) return false;
    try
    {
        FLabEdit Edit(MakeUnique<genesis::SimulationWorld>(*State->World));
        Edit.Apply(genesis::ApplyImpulseCommand{Entity, {1.0, 0.0, 0.0}});
        Edit.Commit(*State, Entity);
    }
    catch (const std::exception& Error)
    {
        UE_LOG(LogTemp, Warning, TEXT("Lab impulse rejected: %hs"), Error.what());
        return false;
    }
    PublishAuthoritativeState();
    return true;
}

bool AGenesisSimulationHost::RemoveLabBody(uint64 Lease, uint64 Entity)
{
    if (!OwnsLab(Lease) || Entity == genesis::invalid_entity_id || Entity != State->Entity) return false;
    try
    {
        FLabEdit Edit(MakeUnique<genesis::SimulationWorld>(*State->World));
        Edit.Apply(genesis::RemoveEntityCommand{Entity});
        Edit.Commit(*State, genesis::invalid_entity_id);
    }
    catch (const std::exception& Error)
    {
        UE_LOG(LogTemp, Warning, TEXT("Lab removal rejected: %hs"), Error.what());
        return false;
    }
    PublishAuthoritativeState();
    return true;
}

AGenesisSimulationHost::FLabReading AGenesisSimulationHost::ReadLab() const
{
    FLabReading Result;
    if (!State || !State->bLab) return Result;
    Result.Tick = State->World->clock().tick();
    Result.Seconds = double(Result.Tick) * double(LabInterval) / 1'000'000.0;
    const auto* Transform = State->World->transform(State->Entity);
    const auto* Physical = State->World->physical(State->Entity);
    if (Transform && Physical)
    {
        Result.Entity = State->Entity;
        Result.Mass = Physical->mass;
        Result.PositionMetres = FVector(Transform->position.x, Transform->position.y, Transform->position.z);
        Result.VelocityMetresPerSecond = FVector(Physical->velocity.x, Physical->velocity.y, Physical->velocity.z);
    }
    return Result;
}

bool AGenesisSimulationHost::SaveLab(uint64 Lease, FString& World, FString& Scheduler) const
{
    if (!OwnsLab(Lease)) return false;
    World = UTF8_TO_TCHAR(State->World->serialize().c_str());
    Scheduler = UTF8_TO_TCHAR(State->Scheduler->serialize().c_str());
    return true;
}

bool AGenesisSimulationHost::RestoreLab(uint64 Lease, const FString& World, const FString& Scheduler,
    uint64 Entity, uint64 Tick, FElapsedLedger Ledger)
{
    if (!OwnsLab(Lease) || Ledger.PendingMicroseconds > Ledger.AcceptedMicroseconds ||
        !IsRepresentableFrameDuration(0.0, Ledger.FractionalMicroseconds)) return false;
    try
    {
        auto Replacement = MakeUnique<genesis::SimulationWorld>(
            genesis::SimulationWorld::deserialize(TCHAR_TO_UTF8(*World)));
        if (Replacement->clock().fixed_interval_microseconds() != LabInterval ||
            Replacement->clock().tick() != Tick || Replacement->clock().paused() ||
            !Replacement->physics_enabled() || Replacement->physics_config() != LabPhysics() ||
            Replacement->collision_configuration() != LabCollision() ||
            Replacement->pair_response_configuration() != LabResponse()) return false;
        const auto Ids = Replacement->entity_ids();
        const bool bHasBody = Entity != genesis::invalid_entity_id;
        if (Ids.size() != (bHasBody ? 2 : 1) || (bHasBody && !Replacement->alive(Entity))) return false;
        for (const auto Id : Ids)
        {
            const auto* Transform = Replacement->transform(Id);
            const auto* Physical = Replacement->physical(Id);
            const auto* Shape = Replacement->collider(Id);
            const bool bStop = Id != Entity;
            if (!Transform || !Physical || !Shape || *Shape != LabShape(bStop)) return false;
            if (bStop && (Transform->position != LabStop || *Physical != LabPhysical(0.0))) return false;
            if (!bStop && (!ValidLabMass(Physical->mass) || Physical->body_type != genesis::BodyType::Dynamic ||
                !Physical->active || Physical->accumulated_force != genesis::Vec3{} ||
                Transform->position.y != LabOrigin.y || Transform->position.z != LabOrigin.z ||
                Transform->position.x < LabOrigin.x || Transform->position.x > LabStop.x ||
                Physical->velocity.x < 0.0 || Physical->velocity.x > 2.5 ||
                Physical->velocity.y != 0.0 || Physical->velocity.z != 0.0)) return false;
        }
        const std::string EncodedScheduler = TCHAR_TO_UTF8(*Scheduler);
        std::istringstream SchedulerFields(EncodedScheduler);
        std::string Token;
        for (int Field = 0; Field < 10; ++Field) SchedulerFields >> Token;
        if (!(SchedulerFields >> Token) || Token != "0") return false;
        auto Bound = MakeUnique<genesis::scheduler::Scheduler>(
            genesis::scheduler::Scheduler::restore(*Replacement, EncodedScheduler));
        const auto& Status = Bound->status();
        if (Bound->serialize() != EncodedScheduler ||
            Bound->config().fixed_interval_microseconds != LabInterval ||
            Bound->config().max_ticks_per_invocation != 64 || Bound->config().max_queue != 64 ||
            Status.paused || Status.tick_debt || Status.accumulated_microseconds) return false;
        State->Scheduler.Reset();
        State->World = MoveTemp(Replacement);
        State->Scheduler = MoveTemp(Bound);
        State->Entity = Entity;
        ControlledElapsed = Ledger;
    }
    catch (const std::exception& Error)
    {
        UE_LOG(LogTemp, Warning, TEXT("Lab restore rejected: %hs"), Error.what());
        return false;
    }
    PublishAuthoritativeState();
    return true;
}

AGenesisSimulationHost::AGenesisSimulationHost()
{
    PrimaryActorTick.bCanEverTick = true;
    SimulationProxy = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("AuthoritativeSimulationProxy"));
    RootComponent = SimulationProxy;
    SimulationProxy->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    SimulationProxy->SetSimulatePhysics(false);
}
AGenesisSimulationHost::~AGenesisSimulationHost(){ delete State; State = nullptr; }
void AGenesisSimulationHost::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
#if WITH_DEV_AUTOMATION_TESTS
    bAutomationOversizedCandidate = false;
#endif
    delete State;
    State = nullptr;
    Super::EndPlay(EndPlayReason);
}

void AGenesisSimulationHost::BeginPlay()
{
    Super::BeginPlay();
    InitializeForAutomation();
}
void AGenesisSimulationHost::InitializeForAutomation()
{
    if (State) return;
    State = new FState();
    State->World = MakeUnique<genesis::SimulationWorld>(0, 1000);
    State->Entity = State->World->create_entity();
    State->World->register_component(State->Entity, genesis::ComponentType::Transform);
    State->World->register_component(State->Entity, genesis::ComponentType::Physical);
    genesis::Transform T; T.position = {0.0, 0.0, 0.0};
    genesis::PhysicalState P; P.mass = 1.0; P.velocity = {1.0, 0.0, 0.0}; P.body_type = genesis::BodyType::Dynamic;
    State->World->set_transform(State->Entity, T); State->World->set_physical(State->Entity, P);
    genesis::PhysicalSimulationConfig C; C.fixed_interval_seconds = .001; C.gravity = {0,0,0}; C.floor_collision = false;
    State->World->configure_physics(C, true);
    // Bind the scheduler only after direct bootstrap mutations have established
    // the world's authoritative sequence watermark.
    State->Scheduler = MakeUnique<genesis::scheduler::Scheduler>(*State->World, genesis::scheduler::SchedulerConfig{1000, 64, 64});
    if (UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"))) SimulationProxy->SetStaticMesh(Mesh);
    UE_LOG(LogTemp, Display, TEXT("GENESIS_LAB initialized entity=%llu physics=1"), (unsigned long long)State->Entity);
}

void AGenesisSimulationHost::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds); if (!State || !State->Scheduler) return;
    if (State->Mode == EAdvancementMode::Controlled || State->Mode == EAdvancementMode::Paused || State->Mode == EAdvancementMode::Faulted) return;
    uint64 Micros = 0;
    if (!AccumulateFrameMicroseconds(DeltaSeconds, FractionalMicros, Micros))
    {
        UE_LOG(LogTemp, Error, TEXT("GENESIS_LAB frame delta is not representable as uint64 microseconds"));
        return;
    }
    ObserveAdvanceDispatch();
    const auto Result = State->Scheduler->advance_elapsed(Micros);
    if (!Result.accepted) UE_LOG(LogTemp, Warning, TEXT("GENESIS_LAB scheduler rejected elapsed=%llu processed=%llu"), (unsigned long long)Micros, (unsigned long long)Result.processed_ticks);
    PublishAuthoritativeState();
}
bool AGenesisSimulationHost::AccumulateFrameMicroseconds(float DeltaSeconds, double& Remainder, uint64& WholeMicroseconds)
{
    const double ExactMicros = double(DeltaSeconds) * 1000000.0 + Remainder;
    if (!FMath::IsFinite(DeltaSeconds) || DeltaSeconds < 0.f || !IsRepresentableFrameDuration(ExactMicros, Remainder))
        return false;
    WholeMicroseconds = uint64(FMath::FloorToDouble(ExactMicros));
    Remainder = ExactMicros - double(WholeMicroseconds);
    return true;
}
bool AGenesisSimulationHost::IsRepresentableFrameDuration(double ExactMicros, double FractionalRemainder)
{
    return std::isfinite(ExactMicros) && std::isfinite(FractionalRemainder) && FractionalRemainder >= 0.0 && FractionalRemainder < 1.0 && ExactMicros >= 0.0 && ExactMicros < std::ldexp(1.0, 64);
}
uint64 AGenesisSimulationHost::AcquireControlledAdvancement()
{
    static uint64 LastLease = 0;
    if (!IsInGameThread() || !IsVisualProofHostAvailable() || IsActorBeingDestroyed() ||
        State->Mode != EAdvancementMode::Realtime || LastLease == MAX_uint64) return 0;
    State->Mode = EAdvancementMode::Controlled;
    ControlledElapsed = {};
    return State->ControlledLease = ++LastLease;
}
bool AGenesisSimulationHost::ReleaseControlledAdvancement(uint64 Lease)
{
    if (!IsInGameThread() || !State || !Lease || State->ControlledLease != Lease) return false;
    State->ControlledLease = 0;
    State->Mode = EAdvancementMode::Realtime;
    return true;
}
AGenesisSimulationHost::EAdvancementMode AGenesisSimulationHost::GetAdvancementMode() const
{
    return State ? State->Mode : EAdvancementMode::Faulted;
}
bool AGenesisSimulationHost::IsVisualProofHostAvailable() const
{
    return State && State->World && State->Scheduler;
}
bool AGenesisSimulationHost::AdvanceElapsedMicroseconds(uint64 Microseconds)
{
    if (!State || State->Mode != EAdvancementMode::Realtime) return false;
    ObserveAdvanceDispatch();
    const auto Result = State->Scheduler->advance_elapsed(Microseconds);
    if (!Result.accepted) return false;
    PublishAuthoritativeState();
    return true;
}

AGenesisSimulationHost::EControlledAdvance AGenesisSimulationHost::AdvanceControlled(uint64 Lease, uint64 ExpectedTick, uint64 RequestedTicks, uint64 TargetTick)
{
    if (!IsInGameThread() || !State || !Lease || State->ControlledLease != Lease) return EControlledAdvance::Unauthorized;
    const uint64 Before = GetAuthoritativeTick();
    if (Before != ExpectedTick) return EControlledAdvance::UnexpectedTick;
#if WITH_DEV_AUTOMATION_TESTS
    if (bAutomationOversizedCandidate)
    {
        bAutomationOversizedCandidate = false;
        ++RequestedTicks;
    }
    AutomationAdvanceDetail = FString::Printf(TEXT("candidate=%llu target=%llu dispatch=not_called"), RequestedTicks, TargetTick);
#endif
    // Whole-tick input can only add RequestedTicks to the existing debt.
    // Bound the scheduler's actual budget before dispatching to the world.
    const uint64 Debt = State->Scheduler->status().tick_debt;
    const uint64 Limit = State->Scheduler->config().max_ticks_per_invocation;
    const uint64 Budget = FMath::Min(Debt, Limit) + FMath::Min(RequestedTicks, Limit);
    const uint64 Candidate = FMath::Min(Budget, Limit);
    if (!RequestedTicks || RequestedTicks > 64 || Before > TargetTick ||
        RequestedTicks > TargetTick - Before || Candidate > TargetTick - Before || Candidate > RequestedTicks)
    {
        return EControlledAdvance::TargetExceeded;
    }
    ObserveAdvanceDispatch();
#if WITH_DEV_AUTOMATION_TESTS
    const double SchedulerStart = FPlatformTime::Seconds();
#endif
    const auto Result = State->Scheduler->advance_elapsed(RequestedTicks * State->Scheduler->config().fixed_interval_microseconds);
    const uint64 After = GetAuthoritativeTick();
#if WITH_DEV_AUTOMATION_TESTS
    AutomationSchedulerSeconds += FPlatformTime::Seconds() - SchedulerStart;
    AutomationAdvanceDetail = FString::Printf(TEXT("requested=%llu accepted=%d processed=%llu message=%s"),
        RequestedTicks, Result.accepted, Result.processed_ticks, UTF8_TO_TCHAR(Result.message.c_str()));
#endif
    if (!Result.accepted) return EControlledAdvance::SchedulerRejected;
    if (After == Before) return EControlledAdvance::NoProgress;
    if (After < Before || After > TargetTick || After - Before != RequestedTicks || Result.processed_ticks != RequestedTicks)
        return EControlledAdvance::UnexpectedTick;
    PublishAuthoritativeState();
    return EControlledAdvance::Advanced;
}

AGenesisSimulationHost::EControlledAdvance AGenesisSimulationHost::AdvanceControlledFrame(
    uint64 Lease, uint64 ExpectedTick, uint64 TargetTick, float DeltaSeconds)
{
    if (!IsInGameThread() || !State || !Lease || State->ControlledLease != Lease) return EControlledAdvance::Unauthorized;
    if (GetAuthoritativeTick() != ExpectedTick) return EControlledAdvance::UnexpectedTick;
    if (ExpectedTick >= TargetTick) return EControlledAdvance::TargetExceeded;
    double Remainder = ControlledElapsed.FractionalMicroseconds;
    uint64 Micros = 0;
    if (!AccumulateFrameMicroseconds(DeltaSeconds, Remainder, Micros) ||
        Micros > MAX_uint64 - ControlledElapsed.AcceptedMicroseconds)
        return EControlledAdvance::InvalidElapsed;

    ControlledElapsed.FractionalMicroseconds = Remainder;
    ControlledElapsed.AcceptedMicroseconds += Micros;
    ControlledElapsed.PendingMicroseconds += Micros;
    const auto& Config = State->Scheduler->config();
    const uint64 Budget = FMath::Min<uint64>(64, Config.max_ticks_per_invocation);
    const uint64 Ticks = FMath::Min(FMath::Min(Budget, TargetTick - ExpectedTick),
        ControlledElapsed.PendingMicroseconds / Config.fixed_interval_microseconds);
    if (!Ticks) return EControlledAdvance::WaitingForTime;
    const auto Result = AdvanceControlled(Lease, ExpectedTick, Ticks, TargetTick);
    const uint64 ActualTick = GetAuthoritativeTick();
    if (ActualTick >= ExpectedTick && ActualTick - ExpectedTick <= Ticks)
        ControlledElapsed.PendingMicroseconds -= (ActualTick - ExpectedTick) * Config.fixed_interval_microseconds;
    return Result;
}

void AGenesisSimulationHost::ObserveAdvanceDispatch()
{
#if WITH_DEV_AUTOMATION_TESTS
    if (AutomationAdvanceObserver) AutomationAdvanceObserver(false);
#endif
}

void AGenesisSimulationHost::PublishAuthoritativeState()
{
    if (State->bLab)
    {
        AuthoritativeTick = State->World->clock().tick();
        const bool bVisible = State->Entity != genesis::invalid_entity_id;
        SimulationProxy->SetVisibility(bVisible);
        SimulationProxy->SetCollisionEnabled(bVisible ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
        if (!bVisible) AuthoritativePositionMetres = 0.0;
    }
    if (const genesis::Transform* T = State->World->transform(State->Entity))
    {
        AuthoritativeTick = State->World->clock().tick(); AuthoritativePositionMetres = T->position.x;
        SimulationProxy->SetWorldLocation(FVector(T->position.x * 100.0, T->position.y * 100.0, T->position.z * 100.0));
#if WITH_DEV_AUTOMATION_TESTS
        if (AutomationAdvanceObserver) AutomationAdvanceObserver(true);
#endif
    }
}
bool AGenesisSimulationHost::PauseSimulation()
{
    if (!State || State->ControlledLease) return false;
    State->Mode = EAdvancementMode::Paused;
    State->Scheduler->pause();
    return true;
}
bool AGenesisSimulationHost::ResumeSimulation()
{
    if (!State || State->ControlledLease) return false;
    State->Scheduler->resume();
    if (State->Mode == EAdvancementMode::Paused) State->Mode = EAdvancementMode::Realtime;
    return true;
}
bool AGenesisSimulationHost::StepSimulation()
{
    return AdvanceLogicalMicroseconds(1000);
}
bool AGenesisSimulationHost::AdvanceLogicalMicroseconds(uint64 Microseconds)
{
    if (!State || !State->Scheduler || State->ControlledLease) return false;
    if (Microseconds % 1000 != 0) return false;
    const uint64 TickCount = Microseconds / 1000;
    if (TickCount == 0 || TickCount > 64) return false;
    for (uint64 Tick = 0; Tick < TickCount; ++Tick)
    {
        ObserveAdvanceDispatch();
        const auto Result = State->Scheduler->manual_step(1);
        if (!Result.accepted || Result.processed_ticks != 1)
        {
            UE_LOG(LogTemp, Error, TEXT("GENESIS_LAB manual step rejected tick=%llu processed=%llu message=%s"), (unsigned long long)Tick, (unsigned long long)Result.processed_ticks, UTF8_TO_TCHAR(Result.message.c_str()));
            return false;
        }
    }
    PublishAuthoritativeState();
    return true;
}

#if WITH_DEV_AUTOMATION_TESTS
bool AGenesisSimulationHost::InjectAdvancementFault(EAutomationFault Fault)
{
    if (!State || !State->ControlledLease) return false;
    switch (Fault)
    {
    case EAutomationFault::RejectionWatermark:
        return State->World->apply({MAX_uint64 - 1, genesis::CreateEntityCommand{}}).accepted;
    case EAutomationFault::PausedScheduler:
        State->Scheduler->pause();
        return true;
    case EAutomationFault::OversizedCandidate:
        bAutomationOversizedCandidate = true;
        return true;
    case EAutomationFault::ExternalTick:
        ObserveAdvanceDispatch();
        return State->Scheduler->manual_step(1).accepted;
    }
    return false;
}
FString AGenesisSimulationHost::ObserveSchedulerForAutomation() const
{
    return State ? UTF8_TO_TCHAR(State->Scheduler->serialize().c_str()) : TEXT("NOT_APPLICABLE_WORLD_DESTROYED");
}
uint64 AGenesisSimulationHost::GetControlledLeaseForAutomation() const
{
    return State ? State->ControlledLease : 0;
}
uint64 AGenesisSimulationHost::ObserveCanonicalHashForAutomation() const
{
    return State ? State->World->canonical_hash() : 0;
}
#endif
uint64 AGenesisSimulationHost::GetAuthoritativeTick() const { return State && State->World ? State->World->clock().tick() : 0; }
FVector AGenesisSimulationHost::GetActualProxyLocation() const { return SimulationProxy ? SimulationProxy->GetComponentLocation() : FVector::ZeroVector; }
double AGenesisSimulationHost::GetActualVelocityX() const { const genesis::PhysicalState* P = State && State->World ? State->World->physical(State->Entity) : nullptr; return P ? P->velocity.x : 0.0; }
bool AGenesisSimulationHost::IsChaosSimulationDisabled() const { return SimulationProxy && !SimulationProxy->IsSimulatingPhysics() && SimulationProxy->GetCollisionEnabled() == ECollisionEnabled::NoCollision; }
