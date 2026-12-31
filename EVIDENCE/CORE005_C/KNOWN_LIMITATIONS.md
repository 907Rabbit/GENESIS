# GENESIS CORE-005-C — Known Limitations

1. **Procedural Chunk Features**: Outer 80 m x 80 m streamed chunks deterministically spawn and unload graphite architectural ruins/monoliths with bounded memory (<=25 active chunks); major named landmarks remain placed at fixed coordinates.
2. **Authoritative Simulation Scope**: Authoritative GENESIS physics runs exclusively through `AGenesisSimulationHost` (Chaos disabled on both Lab 01 and Field Pad 02 proxies). Player locomotion uses Unreal `ACharacter` navigation.
3. **Native DualShock 3 Hardware Confirmation Outstanding**: Physical Sony DualShock 3 (`USB\VID_054C&PID_0268`) hardware input remains unconfirmed on DESKTOP-9BGF97S.
4. **No Human Playtest Recorded**: All CORE-005-C qualification runs (NullRHI, D3D12 Editor, D3D12 Packaged Win64) are automated; interactive playtesting by Travis is still needed.
5. **RawInput Deprecation**: UE 5.8 flags RawInput as deprecated; legacy `BindAction`/`BindAxis` bindings remain in use.
6. **Hardware Envelope & Historical Provenance**: Qualified on DESKTOP-9BGF97S (Intel Iris Xe integrated graphics, no discrete NVIDIA GPU, ~95.74 GiB RAM) at ~27 FPS (1280x720 D3D12). Historical `GenesisGraphite` provenance limitation from B3 remains retained unchanged.
