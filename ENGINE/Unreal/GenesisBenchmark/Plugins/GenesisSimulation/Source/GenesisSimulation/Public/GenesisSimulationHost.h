#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GenesisSimulationHost.generated.h"

UCLASS()
class GENESISSIMULATION_API AGenesisSimulationHost final : public AActor
{
    GENERATED_BODY()
public:
    enum class EAdvancementMode : uint8 { Realtime, Controlled, Paused, Faulted };
    AGenesisSimulationHost();
    virtual ~AGenesisSimulationHost();
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
    void InitializeForAutomation();
    virtual void Tick(float DeltaSeconds) override;
    UFUNCTION(BlueprintCallable) bool PauseSimulation();
    UFUNCTION(BlueprintCallable) bool ResumeSimulation();
    UFUNCTION(BlueprintCallable) bool StepSimulation();
    bool AdvanceLogicalMicroseconds(uint64 Microseconds);
    bool AdvanceElapsedMicroseconds(uint64 Microseconds);
    enum class EControlledAdvance : uint8 { Advanced, Unauthorized, UnexpectedTick, TargetExceeded, SchedulerRejected, NoProgress, WaitingForTime, InvalidElapsed };
    struct FElapsedLedger
    {
        uint64 AcceptedMicroseconds = 0;
        uint64 PendingMicroseconds = 0;
        double FractionalMicroseconds = 0.0;
    };
    // Game-thread lease. Zero is reserved for an unowned host.
    uint64 AcquireControlledAdvancement();
    bool ReleaseControlledAdvancement(uint64 Lease);
    EControlledAdvance AdvanceControlled(uint64 Lease, uint64 ExpectedTick, uint64 RequestedTicks, uint64 TargetTick);
    EControlledAdvance AdvanceControlledFrame(uint64 Lease, uint64 ExpectedTick, uint64 TargetTick, float DeltaSeconds);
    FElapsedLedger GetControlledElapsedLedger() const { return ControlledElapsed; }
    struct FLabReading
    {
        uint64 Entity = 0;
        uint64 Tick = 0;
        double Seconds = 0.0;
        double Mass = 0.0;
        FVector PositionMetres = FVector::ZeroVector;
        FVector VelocityMetresPerSecond = FVector::ZeroVector;
    };
    bool ConfigureLab(uint64 Lease);
    bool SpawnLabBody(uint64 Lease, double Mass);
    bool ImpulseLabBody(uint64 Lease, uint64 Entity);
    bool RemoveLabBody(uint64 Lease, uint64 Entity);
    FLabReading ReadLab() const;
    bool SaveLab(uint64 Lease, FString& World, FString& Scheduler) const;
    bool RestoreLab(uint64 Lease, const FString& World, const FString& Scheduler,
        uint64 Entity, uint64 Tick, FElapsedLedger Ledger);
#if WITH_DEV_AUTOMATION_TESTS
    // Instrumentation observes this host's real controller advancement boundary.
    static TFunction<void(bool)> AutomationAdvanceObserver;
    enum class EAutomationFault : uint8 { RejectionWatermark, PausedScheduler, OversizedCandidate, ExternalTick };
    bool InjectAdvancementFault(EAutomationFault Fault);
    FString ObserveSchedulerForAutomation() const;
    uint64 ObserveCanonicalHashForAutomation() const;
    double AutomationSchedulerSeconds = 0.0;
    uint64 GetControlledLeaseForAutomation() const;
    FString AutomationAdvanceDetail;
#endif
    EAdvancementMode GetAdvancementMode() const;
    bool IsVisualProofHostAvailable() const;
    static bool IsRepresentableFrameDuration(double ExactMicros, double FractionalRemainder);
    uint64 GetAuthoritativeTick() const;
    FVector GetActualProxyLocation() const;
    double GetActualVelocityX() const;
    bool IsChaosSimulationDisabled() const;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> SimulationProxy;
    UPROPERTY(VisibleAnywhere) int64 AuthoritativeTick = 0;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly) double AuthoritativePositionMetres = 0.0;
private:
#if WITH_DEV_AUTOMATION_TESTS
    bool bAutomationOversizedCandidate = false;
#endif
    struct FState;
    struct FLabEdit;
    FState* State = nullptr;
    double FractionalMicros = 0.0;
    FElapsedLedger ControlledElapsed;
    static bool AccumulateFrameMicroseconds(float DeltaSeconds, double& Remainder, uint64& WholeMicroseconds);
    void PublishAuthoritativeState();
    void ObserveAdvanceDispatch();
    bool OwnsLab(uint64 Lease) const;
};
