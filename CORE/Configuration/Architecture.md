# Runtime architecture contract

GENESIS is divided into four dependency directions:

```text
Content / Engine adapters
          ↓
Presentation  ←  Application orchestration
          ↓                 ↓
Simulation domains  →  Persistence and event history
```

## Rules

- Simulation domains own state and deterministic updates; they do not call Unity or Unreal APIs.
- Engine adapters translate input, rendering, physics queries, audio, and platform services.
- The event system is the cross-domain communication boundary.
- Every persistent entity has a stable identity independent of scene load state.
- Every procedural generator accepts an explicit seed.
- Schedulers expose simulation frequency and fidelity level.
- Optional local AI can enrich agents but cannot be required for core progression.
- Save data records causes and significant events, not only the latest visual state.

## First domain contracts

- `EntityId` — stable identity for objects, inhabitants, machines, and locations.
- `WorldSeed` — deterministic seed and version for generated content.
- `SimulationClock` — local and universe time with pause, catch-up, and branch support.
- `WorldEvent` — immutable event record with timestamp, participants, cause, and consequences.
- `FidelityLevel` — F0 active entity through F7 archived universe.
- `RealityId` — persistent identity for a world, timeline, or dimensional layer.
