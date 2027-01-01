# GENESIS CORE-006 Cumulative Summary Report (Increment A)

CORE-006 begins the survival and resources phase from the closed CORE-005 open world (26 sites, 18 research specimens).

- **Latest Qualified Build**: G:\GENESIS\PLAYABLE\CORE006_A (546.14 MiB, -nodebuginfo)
- **Latest Executable SHA-256**: 77434E58EF48D1C9912667BA43C67E01B9DB1ACFFF06728DD5481FA626BAB4D9
- **Protected Source Baselines**: **198/198 PASS** (0 violations)
- **Grayscale Purity**: **41/41 PASS** in the qualifying editor and packaged runs (0 non-grayscale pixels)

| Increment | Key Additions | Packaged FPS (Perf) | Build Path | Executable SHA-256 |
|---|---|---:|---|---|
| **CORE-006-A** | Finite resource nodes RN-SCRAP-01 (Collapsed Stack Alley), RN-STONE-01 (Mountain Stream Crossing), RN-CELL-01 (Rocket Fuel Depot); existing [K]; minimal resource counts on [B] | **237.3638 FPS** QUIET (mean CPU 7.13%, max CPU 12.29%, llama-server delta 1.281 s); Editor 220.3048 FPS QUIET | CORE006_A | 77434E58EF48D1C9912667BA43C67E01B9DB1ACFFF06728DD5481FA626BAB4D9 |

## Controls and Notes
- **[K]**: Unchanged specimen collection and CORE rail loading. When no specimen is within 22 m, collects a resource node within 9 m.
- No new keys; DefaultInput.ini is unchanged. Binding audit: 31 mapped actions, 31 bound actions, 0 unbound, 0 key conflicts.
- PLAYABLE\CORE006_A_initial_unshipped is the superseded first CORE-006-A package. It remains on disk and is not shipped. All prior CORE-004 and CORE-005 builds are retained. Total PLAYABLE footprint: 16.35 GiB.
- Resource counts and depleted nodes last for the current session; persistence is planned for CORE-006-C.
- Next increment: CORE-006-B, inventory and carrying mass. Not started.
- No human playtest has happened. No DualShock 3 hardware check has happened.
