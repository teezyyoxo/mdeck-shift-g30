<!-- SPDX-License-Identifier: MPL-2.0 -->
# MDeck Shift · Changelog

This fork tracks its own [VERSION](VERSION). The development packages use [`tg-mdeck-shift`](release/package.args) to keep catalog installations separate.

## 0.1.2 · December 22, 2026

- Centered the top-menu hint on Shift, [Launch](screenshots/shift-launch.png) and [Warm-up](screenshots/shift-warmup.png).
- Grouped the page dots and page number on the lower left to keep the middle clear.

![Shift lights approaching the configured RPM with the gear centered](screenshots/shift-sim.png)

[View all screenshots](README.md#screenshots) · Developer preview 0.1.2 · Sequence 1002

Desktop simulation. In-car testing is pending.

## 0.1.1 · December 22, 2026

During an update, the app now holds its lease and sends heartbeats until Manager ends the check. This check opens no display and requests no vehicle data. Normal launches and permissions are unchanged.

Developer package sequence 1001. In-car validation pending.

## 0.1.0 · December 21, 2026

Development started December 21, 2026. Hardware validation is pending.

### Shift and warm-up

- Poll the primary bank first. Start per-bank delays at two seconds after three unsuccessful polls and cap them at sixteen seconds.
- Pair consecutive alternating probes only when the opposite bank just replied. A skipped or stale poll cannot establish that a second bank is absent.
- Return a responding bank to its normal schedule without resetting the other bank’s timer.
- Removed the unused `driving.mode` request from the car-data list. Preserved gear, speed, RPM and temperature.
- Added host cases for cooldown and recovery. The shift point and timer behavior are unchanged.

### Fork history

- Started the independent preview series with a new [README](README.md), original banner, build steps and roadmap. The QNX build uses VERSION for the startup log. Pass the same version to the packager.
- Based on [mohamaddude1/mdeck-shift · 0.3.12](https://github.com/mohamaddude1/mdeck-shift/tree/71068b3143b9032c6d95d28163a9a92ffcfa828e) at [`71068b31`](https://github.com/mohamaddude1/mdeck-shift/commit/71068b3143b9032c6d95d28163a9a92ffcfa828e). [Earlier history](https://github.com/mohamaddude1/mdeck-shift/commits/71068b3143b9032c6d95d28163a9a92ffcfa828e/) stays with the original project.
