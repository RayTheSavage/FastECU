# 2015-2021 WRX ROM Features Data

This directory contains the bundled ROM feature patch definitions for 2015-2021 Subaru WRX
Hitachi SH72543R (2 MB) and SH72544R (2.5 MB) calibrations:

- `map-switching.json`: 2-map (2015-2018) and 4-map (2019-2021) map switching with built-in
  launch control, flat-foot shift, optional rolling launch, start-on-last-map, and optional
  phone launch RPM (manual + CVT; Flex Fuel omitted).
- `rolling-launch.json`: Standalone rolling launch with boost-building launch control,
  flat-foot shift, and optional phone launch RPM (manual).
- `launch-control.json`: Standalone launch control with optional flat-foot shift (manual).
- `dam-light.json`: DAM knock-learning warning light on the check engine light (manual + CVT,
  stacks alongside any of the above).

## Provenance and safety

Derived from [RayTunedWindowsApp](https://github.com/RayTheSavage/RayTunedWindowsApp) and
[RayTuned-ROM-Features](https://github.com/RayTheSavage/RayTuned-ROM-Features).
These files contain only the added feature code, target addresses, and SHA-256 stock program
fingerprints — no factory ROM bytes or factory calibration tables are distributed.

Every patch application verifies the stock program SHA-256, checks that the target flash
region is blank (`0xFF`), verifies factory call sites before patching, never modifies the
boot block or checksum trailer, and can be cleanly reversed to exact factory bytes.
