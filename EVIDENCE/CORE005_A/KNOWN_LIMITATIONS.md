# GENESIS CORE-005-A — Known Limitations

1. **Bounded Open-World Extent**: The procedural graphite basin covers 400 m x 400 m (5x5 chunked procedural mesh terrain) ringed by perimeter ridges; world streaming and infinite procedural generation are deferred to later CORE-005 increments.
2. **Authoritative Simulation Scope**: Authoritative GENESIS rigid-body physics remains concentrated on the Laboratory 01 inertia rail via `AGenesisSimulationHost` (Chaos disabled on authoritative proxies). Player locomotion uses standard Unreal `ACharacter` navigation over procedural terrain collision.
3. **Native DualShock 3 Hardware Confirmation Outstanding**: Physical Sony DualShock 3 (`USB\VID_054C&PID_0268`) hardware input remains unconfirmed on DESKTOP-9BGF97S (only an idle Xbox 360 XInput controller was detected during earlier probing).
4. **No Human Playtest Recorded**: All CORE-005-A qualification runs (NullRHI, D3D12 Editor, D3D12 Packaged Win64) are automated; interactive playtesting by the project owner is still needed.
5. **RawInput Deprecation**: UE 5.8 flags the RawInput plugin as deprecated; legacy `BindAction`/`BindAxis` bindings remain in use.
6. **Hardware Envelope & Historical Provenance**: Qualified on DESKTOP-9BGF97S (Intel Iris Xe integrated graphics, no discrete NVIDIA GPU, ~95.74 GiB RAM) at ~28.1–28.3 FPS (1280x720 D3D12). The historical `GenesisGraphite` provenance limitation from B3 remains retained unchanged.
