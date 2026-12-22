<!-- SPDX-License-Identifier: MPL-2.0 -->
<p align="center">
  <img src="docs/hero.jpg" alt="MDeck Shift · G30 edition for NBT Evo" width="1200" />
</p>

<p align="center">
  <a href="CHANGELOG.md"><img src="docs/status.svg" alt="Preview 0.1.2 · NBT Evo · Bridge 1.20 · MPL-2.0" width="491" /></a>
</p>

<p align="center">
  <strong>Pick a shift point. See the gap.</strong><br />
  Keep the gear in the center, watch the lights converge and review temperatures after a run.
</p>

<p align="center">
  <a href="#three-views">Three views</a> &nbsp;·&nbsp;
  <a href="#screenshots">Screenshots</a> &nbsp;·&nbsp;
  <a href="#build">Build</a> &nbsp;·&nbsp;
  <a href="#roadmap">Roadmap</a> &nbsp;·&nbsp;
  <a href="CHANGELOG.md">Changelog</a>
</p>

> [!IMPORTANT]
> **Developer preview.** This fork uses [`tg-mdeck-shift`](release/package.args) and appears as **MDeck Shift Dev**. No signed build has been published. Use the controls only while parked.

## Three views

| View | What it shows | How to use it |
| --- | --- | --- |
| **Shift** | Gear, speed, RPM and converging shift lights | Turn the wheel to cycle Full, Gear and RPM. |
| **Launch** | Elapsed time and splits | Review a completed run while parked. |
| **Warm-up** | Oil, coolant and transmission temperature | Set the oil target in Options. |

Open **OPTIONS** to select mph or km/h, set a shift point from 5,000 to 7,500 rpm in 100 rpm increments, or change DME mode. The lights are a visual reference. The app cannot command a shift.

## Screenshots

These 0.1.2 simulator screens show the centered top-menu hint. The page dots and counter share the lower left. All speeds and split times are simulated.

**Shift lights**

![Shift lights approaching the configured RPM with the gear centered](screenshots/shift-sim.png)

**Launch**

![Simulated completed run with elapsed time and splits](screenshots/shift-launch.png)

**Warm-up**

![Oil, coolant and transmission temperatures with the third page selected](screenshots/shift-warmup.png)

## Single or twin?

Auto checks the primary engine computer first. Four qualifying misses from the second bank while the first responds switch the display to a single dial. A silent connection leaves the bank count unknown. You can also select **Single** or **Twin** manually.

When both banks report RPM, Shift uses the higher value and keeps both readings visible. Repeated misses slow down only the affected bank. iDrive can still supply the RPM fallback. Use the timer only on a closed course and configure the display while parked.

## Updating a Dev install

For 0.1.2, sign sequence **1002** with the same developer key you used for the previous Dev installation. During an update, the app holds its lease and sends heartbeats until Manager ends the check. This check opens no display and requests no vehicle data. Normal launches and permissions are unchanged.

Run `python3 tests/check_update.py PATH_TO_HOST_BINARY` on Linux to check the lease, heartbeats and shutdown with the desktop app. Use a build of `src/main.cpp` linked to the pinned host SDK.

## Build

The host tests need Python 3 and a C++11 compiler. Install Pillow for the optional simulator renders in `screenshots/`.

```sh
make test
make sim
```

Use the [pinned SDK](https://github.com/NBTFoundry/sdk/tree/0ea6d572efcde40a8f32a22d41b224fd50cd980b) in `../sdk` with its submodules. For the head unit, run `make -C ../sdk toolchain` once, then `make qnx`. Signing is a separate step. See the [original build and usage notes](https://github.com/mohamaddude1/mdeck-shift/blob/71068b3143b9032c6d95d28163a9a92ffcfa828e/README.md) for additional dependencies and background.

## Roadmap

- [x] Prioritize the primary bank and slow retries on silent banks.
- [ ] Check single-dial transitions and signal recovery on a physical unit.
- [ ] Compare the warm-up indicators with independently verified temperatures.

## Credits

This independent [NBT Manager](https://github.com/NBTFoundry/manager) fork starts from [mohamaddude1/mdeck-shift](https://github.com/mohamaddude1/mdeck-shift/tree/71068b3143b9032c6d95d28163a9a92ffcfa828e) · [MPL-2.0](LICENSE). Original MDeck work by Moe Ali. See the [font license](FONT-LICENSE.txt) and [icon terms](release/ICON-LICENSE.md).

---

<p align="center">
  <strong>G30 &nbsp; / &nbsp; NBT Evo</strong><br />
  <a href="https://github.com/teezyyoxo/mdeck-engine-codes-g30">MDeck Engine Codes</a> &nbsp;·&nbsp; <a href="https://github.com/teezyyoxo/mdeck-gauges-g30">MDeck Gauges</a> &nbsp;·&nbsp; <strong>MDeck Shift</strong> &nbsp;·&nbsp; <a href="https://github.com/teezyyoxo/nbt-manager-decks-g30">NBT Manager Decks</a><br />
  <a href="https://github.com/teezyyoxo/bmw-evo-compass-g30">Compass</a> &nbsp;·&nbsp; <a href="https://github.com/teezyyoxo/nf-gauges-g30">Gauges</a> &nbsp;·&nbsp; <a href="https://github.com/teezyyoxo/nf-diagnostics-g30">Diagnostics</a> &nbsp;·&nbsp; <a href="https://github.com/teezyyoxo/nf-aura-g30">Aura</a>
</p>
