# GENESIS CORE-005-B — Known Limitations

1. **Chunk-Streaming Scope**: Procedural terrain streams deterministically in 80 m x 80 m chunks with a bounded 5x5 window (<=25 active chunks) extending indefinitely beyond 400 m; landmark structures are currently spawned at fixed world coordinates rather than chunk-streamed themselves.
2. **Authoritative Simulation Scope**: Authoritative GENESIS physics runs through `AGenesisSimulationHost` (Chaos disabled on both Lab 01 and Field Pad 02 proxies). Field Pad 02 shares the active authoritative experiment state with Lab 01 via a narrow gameplay-side presentation sync; simultaneous independent multi-bench bodies remain deferred. Player locomotion uses Unreal `ACharacter` navigation.
3. **Native DualShock 3 Hardware Confirmation Outstanding**: Physical Sony DualShock 3 (`USB\VID_054C&PID_0268`) hardware input remains unconfirmed on DESKTOP-9BGF97S.
4. **No Human Playtest Recorded**: All CORE-005-B qualification runs (NullRHI, D3D12 Editor, D3D12 Packaged Win64) are automated; interactive playtesting by Travis is still needed.
5. **RawInput Deprecation**: UE 5.8 flags RawInput as deprecated; legacy `BindAction`/`BindAxis` bindings remain in use.
6. **Hardware Envelope & Historical Provenance**: Qualified on DESKTOP-9BGF97S (Intel Iris Xe integrated graphics, no discrete NVIDIA GPU, ~95.74 GiB RAM) at ~27.2 FPS (1280x720 D3D12). Historical `GenesisGraphite` provenance limitation from B3 remains retained unchanged.
