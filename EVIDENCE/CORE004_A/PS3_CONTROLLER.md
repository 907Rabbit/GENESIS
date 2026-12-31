# CORE-004-A PlayStation 3 controller

The inertia laboratory accepts a PlayStation 3 controller beside the keyboard and mouse. Ordinary walking, looking, sprinting, and jumping stay on the Unreal character. Spawn, mass, select, impulse, remove, pause, step, reset, save, and restore still call the existing laboratory game mode, which owns the GENESIS sample.

## Device paths

| Presentation | How it is read | When it applies |
| --- | --- | --- |
| XInput | `Gamepad_*` actions in `Config/DefaultInput.ini` | Steam Input, DsHidMini XInput mode, SCP, or any other wrapper that exposes the pad as a standard gamepad |
| Native HID `054C:0268` | Engine RawInput plugin, enabled by `GenesisBenchmark.uproject`, mapped to `GenericUSBController_*` | USB or Bluetooth DualShock 3 using the Sony product id |

`bRegisterDefaultDevice` is false. RawInput registers only vendor `054C` product `0268`, so an Xbox pad is not also emitted as a generic controller.

The native profile lists the first 17 buttons and the four stick axes from the DualShock 3 HID report. Button order is Select, L3, R3, Start, D-pad up, D-pad right, D-pad down, D-pad left, L2, R2, L1, R1, Triangle, Circle, Cross, Square, PS. Axes are X, Y, Z, Rz. Stick-up is the low raw value, so Y and Rz are inverted in the device profile and then mapped with a positive scale. Look axes use scale 2.75. GenericUSB stick dead zone is 0.18. Gamepad stick dead zone remains 0.25. Mouse sensitivity remains 0.07.

## Operational mode

A USB DualShock 3 enumerates but does not send play reports until the host reads feature report `0xF2` (17 bytes) and, for some compatible pads, `0xF5` (8 bytes). `GenesisLabPollDualShock3` performs those reads about every two seconds while the laboratory is running, and only opens interfaces whose path contains `VID_054C&PID_0268`. A Bluetooth path containing `BTHENUM` or `BTHLE` receives feature report `F4 42 03 00 00` instead. The extra one-byte output report used by some drivers is not sent, because some compatible pads rumble continuously after it.

If Windows already presents the pad as XInput, the gamepad bindings apply and this wake-up is not required.

## Actions

| DualShock 3 | Laboratory action |
| --- | --- |
| Left stick | Walk |
| Right stick | Look |
| L1 | Sprint |
| Cross | Jump. With the pause menu open, Cross exits. |
| Square | Spawn one sample |
| Triangle | Change the next sample mass |
| R2 | Select the sample under the crosshair |
| Circle | Clear selection |
| R1 | Apply +1 N·s along the rail |
| L2 | Remove the selected sample |
| Start | Pause or resume |
| D-pad right | Step 1 ms while paused |
| D-pad left | Reset the experiment |
| D-pad up / down | Look sensitivity |
| Select | Open or close the pause menu |
| L3 / R3 | Save or restore |

The HUD and pause menu name these buttons in the same absolute grayscale as the rest of the laboratory.

## Verification

`GenesisBenchmarkEditor` and `GenesisBenchmark` Win64 Development both compiled. Logs: `UBT_PS3_EDITOR.log` and `UBT_PS3_GAME.log`. The DualShock source compiled with no warnings after the Windows include cleanup. Unreal Build Tool reports that RawInput is deprecated in 5.8 and still builds it.

NullRHI laboratory qualification: `nullrhi-ps3\gameplay-results.txt` ends in `QUALIFICATION PASS`. The script exit code was 0. The 1 kg sample reached +1.000 m/s and the 2 kg sample reached +0.500 m/s. Pause, step, save, restore, reset, and the measurement-limit hold also passed. The runtime log shows RawInput mounted and `UnrealEditor-RawInput.dll` loaded. `QueryConnectedDevices found 3 devices`. None was vendor `054C` product `0268`, so the operational-mode request was not sent. That matches a machine with no PlayStation 3 controller attached.

Editor D3D12 qualification: `d3d12-editor-ps3\gameplay-results.txt` ends in `QUALIFICATION PASS`. The 1 kg sample reached +1.000 m/s, the 2 kg sample reached +0.500 m/s, and the paused player still moved while the authoritative tick stayed held. `audit_lab_images.py` reported pass true for all seven 1280×720 screenshots, with zero grayscale violations. The pause menu in `07-menu.png` names the DualShock buttons and remains grayscale. An Xbox 360 controller was connected and idle during this run. Windows presents many DualShock 3 drivers under that name, and the game registered it as `XInputController`.

The first two packaged D3D12 runs, `d3d12-ps3` and `d3d12-ps3-2`, failed before this correction. One missed the paused-movement window while a screenshot was still being saved. The other missed the view trace because the aim was taken while the player was still moving. The qualification now aims again at the moment of selection, and a stage timer starts when its screenshot exists.

Win64 package: `PACKAGE_PS3.log` and `PACKAGE_PS3_RESTAGE.log` both report `BUILD SUCCESSFUL`. The staged executable matches the rebuilt game binary and contains the RawInput, GenericUSB, and `054C` controller strings. `DefaultInput.ini` from the project config is in the package, and the RawInput plugin descriptor is staged with it. `Launch GENESIS.cmd` in `G:\GENESIS\PLAYABLE\CORE004_A` starts that build at 1280×720 on D3D12.

The restaged package qualification `d3d12-package-ps3\gameplay-results.txt` ends in `QUALIFICATION PASS`, with the same +1.000 m/s and +0.500 m/s results. Its seven screenshots also pass the grayscale audit at 1280×720 with zero channel violations.

## Physical session, 2026-12-30 19:49

A gamepad was connected. Windows reported it as an Xbox 360 controller, `USB\VID_045E&PID_028E`, Microsoft driver `xusb22`, bus name `XBOX 360 For Windows`. XInput user 0 was streaming: the packet counter moved from 87730 to 88018 while buttons, triggers, and both sticks stayed at rest. That exercises the presence of the XInput path. It does not exercise a button or a stick direction.

The native DualShock 3 node `USB\VID_054C&PID_0268` was not present. Its last arrival and removal were both 2026-12-30 19:34:20, and the bus name then was `USB Gamepad`. A further 25-second watch did not see it. The feature-report wake-up was not sent, and the Sony stick and button report were not read. The session record is [PS3_HARDWARE_20261230.md](PS3_HARDWARE_20261230.md).

## Limits

Native DualShock 3 stick direction, button order, and the operational request remain unconfirmed. The axis order in the RawInput profile assumes the Sony report (X, Y, Z, Rz) rather than a driver that inserts a hat switch ahead of those axes. The RawInput plugin is marked deprecated in Unreal Engine 5.8; the engine still loads a deprecated plugin and logs that fact.

Frozen CORE, R8, scheduler, and Graphite baseline files were not modified. The R4B visual qualification was not rerun and its evidence was not changed.
