# GENESIS · Inertia laboratory

Walk to the long marked bench. Press **Q** to load a 1 kg sample. Aim at the sphere and press **E** or left-click to select it. Press **F** once to apply a 1 N·s impulse along +X. Watch the measured velocity and displacement. Press **P** to hold the reading.

Press **R** to clear the trial and return to the entry. Press **M** to choose the 2 kg sample and repeat. A sample starting from rest should show **+1.000 m/s** at 1 kg and **+0.500 m/s** at 2 kg. The observation station is opposite the rail.

| Key | Action |
| --- | --- |
| WASD / Mouse | Walk and look |
| Left Shift / Space | Sprint and jump |
| Q / M | Spawn one sample and change the next sample's mass |
| E / Left click | Select the sphere in the crosshair |
| Right click | Clear selection |
| F | Apply +1 N·s along the rail |
| Delete | Remove the selected sample |
| P / N | Pause or resume, or step 1 ms while paused |
| R | Reset the experiment and return to the entry |
| F5 / F9 | Save or restore the experiment |
| Escape | Open or close the pause menu |
| [ / ] or D-pad down / up | Decrease or increase look sensitivity |
| Escape, then X | Exit |
| Select, then Cross | Exit when the menu is open |

## PlayStation 3 controller

A DualShock 3 uses the same laboratory actions. Navigation stays on the Unreal character. Sample spawn, impulse, pause, step, reset, measurement display, and the experiment save still go through the GENESIS host.

Two device paths are bound:

- XInput, including Steam Input, DsHidMini XInput mode, and SCP. Unreal sees the pad as a standard gamepad.
- Native HID, vendor `054C` and product `0268`, through the Windows RawInput plugin. Button order follows the native DualShock 3 report: Select, L3, R3, Start, D-pad up, D-pad right, D-pad down, D-pad left, L2, R2, L1, R1, Triangle, Circle, Cross, Square, then PS. No other HID device is registered, so an Xbox pad is not read twice.

A USB DualShock 3 does not send play reports until the host reads its feature reports. The laboratory does that when a `054C:0268` device is present. A Bluetooth pad receives the operational feature report instead. A pad that Windows already exposes as XInput does not need that step.

| DualShock 3 | Action |
| --- | --- |
| Left stick | Walk |
| Right stick | Look |
| L1 | Sprint |
| Cross | Jump. With the menu open, Cross exits. |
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
| L3 / R3 | Save or restore the experiment |

The stick-up direction on the native HID path is inverted in the device profile because the DualShock 3 reports the top of the stick as the low axis value. Keyboard and mouse bindings are unchanged.

Pause also engages at the end of the marked measurement range. Reset to start another trial. The player's Unreal avatar handles navigation and wall collision. The GENESIS world owns the sample, timing and measurements. The prototype has one rail and one sample at a time. Player position and current selection are omitted from the experiment slot. Reset preserves the simulation clock and current run/pause setting.
