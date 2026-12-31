# Physical controller session, 2026-12-30 19:49 local

The laboratory was not launched for this check. The connected device was read with XInput and Windows PnP before any game process opened it.

## What is connected

The live gamepad is an Xbox 360 controller:

| Field | Value |
| --- | --- |
| Device | Xbox 360 Controller for Windows |
| Instance | `USB\VID_045E&PID_028E\000000000001` |
| Bus-reported name | XBOX 360 For Windows |
| Driver | Microsoft `xusb22` 10.0.26100.10068 |
| Parent | Genesys Logic hub `USB\VID_05E3&PID_0610`, port 1 |
| Present | Yes |
| Last arrival | 2026-12-30 19:34:20 |
| Removal | None |

XInput user 0 returned success. Over about three seconds the packet counter advanced from 87730 to 88018, so the pad is streaming. Every sample was buttons `0x0000`, both triggers 0, and both sticks at 0. No button press and no stick travel occurred during the sample. Users 1 through 3 were not connected.

This is the XInput path already bound to `Gamepad_*`. It is not vendor `054C` product `0268`.

## Native DualShock 3

`USB\VID_054C&PID_0268` and its HID child are not present (`CM_PROB_PHANTOM`, `IsPresent` false). Windows last saw that node at 2026-12-30 19:34:20, the same second it was removed. The bus-reported name at that time was `USB Gamepad`, and the driver was Microsoft `HidUsb`. A 25-second watch after 19:49 did not see it return.

The feature-report wake-up was not sent. There was no `054C:0268` interface to open. Stick-up direction and the named DualShock buttons were not read from a Sony report.

## Result

Native DualShock 3 confirmation remains outstanding. The pad plugged in during this session is the Xbox 360 controller, and it was idle.
