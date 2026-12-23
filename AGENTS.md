# AGENTS.md: Flurry (flurry-fm1)

Flurry is a generative snowfall music box for the M-VAVE FM-1 (JieLi AC79 / pi32v2, bare metal). It is an app on
[fm1-base](https://github.com/charlesvestal/fm1-base) and [felucca-bsp](https://github.com/hugelton/felucca-bsp).
Precipitation falls across the screen, and each flake or drop that lands plays a note. The repo is new: nothing is
built yet. This file is the brief and the rules.

Read fm1-base's `AGENTS.md`, `README.md`, `include/plat.h` and `template/` (in `platform/fm1-base/` once it has been
fetched) before writing code. They are the source of truth for the platform. Do not invent APIs, build flags or
behaviour.

## Decide before writing code

- **Licence.** The owner's other FM-1 repos are GPL-3.0-only. With GPL, never enable `ble`/`wifi` on JieLi's binary
  stacks; fm1-base's own Bluetooth stack (`ble_stack = "own"`, MPL-2.0) is fine. MPL-2.0 matches fm1-base and OFFWORLD
  and allows either stack. Ask the owner, then put the SPDX line and the `Copyright (C) 2026 substatica` line in
  every source file.
- **Bluetooth MIDI out:** optional. Ask.

## Layout to set up

This follows the owner's other FM-1 firmwares; see `c:\Repos\murmur-fm1` and `c:\Repos\tape-loops-fm1` for working
examples.

- `app/`: the fm1-base app (`fm1.toml`, `app.h`, `app.c`, `words.tsv`, `docs/MANUAL.md`, `site/landing.md`). Start
  from fm1-base's `template/`, never from another firmware's code. Give it its own `id_prefix` (`FM-1_` and digits;
  check that it collides with no known firmware) and USB names ("FLURRY FM-1").
- `app/dsp/`: the sound engine, portable C with no hardware access, so PC tests can run it.
- `platform/` (git-ignored): fm1-base and felucca-bsp at pinned commits. `tools/fetch_platform.sh` creates it
  (copy murmur's script) and applies `patches/`, if there are any. Pins:
  - `charlesvestal/fm1-base` @ `f5a9d4f89765a285c2d32b9acdf99bae33dc76ec`
  - `hugelton/felucca-bsp` @ `3b42718c7987da38df2fa1f74c78d764a286e0ab` (the commit fm1-base pins)
  Never edit `platform/` without regenerating the patch from it.
- `tools/build.sh`: runs `platform/fm1-base/tools/build.py app "$@"` with
  `JIELI_TOOLCHAIN=${JIELI_TOOLCHAIN:-$HOME/.jieli/toolchain}` and `AC79_SDK=${AC79_SDK:-$HOME/fw-AC79_AIoT_SDK}`.
- `tests/`: host-simulator scenarios and engine tests, with `tests/run_tests.sh`.
- `docs/DESIGN.md` (the design and the RAM and flash budget), `docs/SOURCES.md` (every outside source).
- Add a `CLAUDE.md` that points here.

## Environment (this machine)

- Windows. The JieLi toolchain is Linux x86-64 only, so firmware and host builds run in WSL Ubuntu. From the Bash tool:
  `wsl.exe -e bash -c 'cd /mnt/c/Repos/flurry-fm1 && sh tools/build.sh'`. Do not expand `$HOME` in PowerShell.
- WSL has gcc, Python 3 with Pillow and mido, the toolchain in `~/.jieli/toolchain` and the SDK in
  `~/fw-AC79_AIoT_SDK`.
- On Windows, `python` is the real interpreter; `python3` is the Store alias. Device tools run in Windows Python:
  `platform/fm1-base/tools/fm1_install.py`, `fm1_backup.py`, `fm1_remote.py`.
- The FM-1's USB audio input ("Line (Felucca)") can record its output to check the sound on the device.
- Shell scripts must keep LF line endings; CRLF breaks them in WSL. Add a `.gitattributes` with `*.sh text eol=lf`.

## The design

**Mechanic.** Flakes spawn at the top and fall. When one lands, it plays a note. Its x position picks a degree of
the scale, low notes on the left. Spawns and fall times are whole steps of the tempo, so landings fall on the beat;
wind moves them sideways, so it changes the pitch but not the timing. A few far, smaller background flakes are
silent, for depth. Each landing also goes out as a MIDI note over USB (and Bluetooth, if built).

**The ground.** Snow piles up in drifts (a height per column), and deeper snow muffles the sound a little (a gentle
low-pass). Rain melts the drifts. Freezing rain glazes the ground with ice. PLAY stops the sky, and what is on the
ground stays.

**Weather types (PRESET).** Each type has its own look, fall speed, density and voice:

| Type | Look | Voice |
| --- | --- | --- |
| POWDER | tiny, slow, drifting | soft, high celesta pings |
| FLURRY (default) | sparse big flakes | music-box tines |
| WET SNOW | heavy clumps | low, soft mallets |
| GRAUPEL | small pellets that bounce | glassy plinks, one per bounce, decaying |
| SLEET | slanted, mixed | noisy ticks plus notes |
| HAIL | hard white balls, high bounces | glass and wood, louder |
| FREEZING RAIN | streaks that freeze where they land | notes that freeze and sustain as a shimmer |
| RAIN | streaks and splash ripples | short plucks |

**Controls.** The panel has no printed TEMPO or NOISE labels, so the screen names the knobs.

| Control | Does |
| --- | --- |
| PRESET | the weather type |
| K1 TEMPO | the speed: BPM, fall speed and the landing grid |
| K2 AMOUNT | how many fall |
| K3 WIND | noise wind with gusts, plus sideways drift. Named stops: CALM, BREEZE, GUSTY, GALE, BLIZZARD |
| K4 SPACE | the reverb |
| SELECT | the root note |
| ALGO | the scale (major and minor pentatonic, and a few modes) |
| Keys | play along in the current voice |
| OCT- / OCT+ | the keys' octave |
| PLAY | start or stop the snowfall |
| SAVE | keep the settings |
| MASTER | volume |

**Look.** A night scene of Flurry's own: a dark sky, the ground with its drifts, the falling weather. Nothing from
kris-jangle (in this folder's sibling `c:\Repos\kris-jangle`), and no visuals or aesthetic from handy-1. Draw with
fm1-base's `cv_*` (`device/gfx.c`). The default canvas is 240x144 pixels, so draw in bands or raise `APP_CANVAS_PX`
in `app.h` and count it in the budget.

**The norns leaves script** is the inspiration for falling things playing notes. Take the idea only, no code.

## Sound references (sound only)

Log each in `docs/SOURCES.md` with its licence and commit **before** importing anything. Keep imported files'
headers, mark changes inside them with "(flurry)", and credit them in `fm1.toml`'s `credits`.

- **OFFWORLD** (`swtdr34mz-afk/OFFWORLD` @ `1e587ef`, MPL-2.0), on fm1-base too. In `dsp/engine.c`:
  - Rain: a stereo hiss band (white noise per side, a one-pole low-pass minus a slower one), drops (a pool of 3
    band-passed noise bursts, ~1 ms rise, ~5 ms decay, random pan, 25..420 a second), rumble, and thunder (0.25 s
    rise, ~2.5 s decay, crackle at the start).
  - Wind: `world_sample`'s bed, noise band-limited to roughly 120..900 Hz, its level drifting to a new random target
    every few seconds (the gusts).
  - Knobs that rest on named stops, with breakpoint tables between them.
- **handy-1** (`jakehandy/h1` @ `144e131`, MIT), sound techniques only:
  - `core/inst_haunt.c`: wind through a narrow band-pass tuned to a pitch (a whistle; Flurry's could whistle in the
    key at high WIND).
  - `core/inst_koi.c` RAIN: drops built from partials at 1, 3, 6.2 and 10.1 times the pitch.
  - `core/inst_plunk.c`: a noise splash on each hit, and wind pushing hits off pitch and out across the stereo field.
- The owner's murmur (`c:\Repos\murmur-fm1\app\dsp\reverb.c`) may suit K4. Check its licence header before using it.

## Engine rules

- `app_render` runs in the audio interrupt (256-frame blocks, 5.8 ms at 44.1 kHz). It never waits, allocates or
  touches the flash for writing. `app_frame` (~60 a second) runs the simulation and the screen.
- Landings travel from `app_frame` to the render through a lock-free single-producer, single-consumer queue.
- Single-precision floats and 32-bit integers only: no `double`, no libm (use `fastmath.h`), no 64-bit multiplies.
  The build refuses them.
- No PSRAM. Big buffers (reverb lines, the canvas) go in the `.pool` region (`PLAT_POOL`); account for each one in
  `docs/DESIGN.md`. Budgets: 581 KB flash, 96 KB RAM for `.data`/`.bss`, 336 KB pool.
- Voices: a fixed pool (start at 16), stealing the quietest. 2-operator FM plus filtered noise covers every type.
- Notes released and voices freed on every path (stop, type change, `app_panic`). No stuck notes: test for it.
- Instrument sample clips (if any) end on a fade. A clip cut while it still sounds clicks.

## Verification

- Host simulator first: `sh tools/build.sh --host`, then scenarios with `wait`/`tap`/`turn`/`key`/`expect`/`wav`
  (fm1-base's `template/tests/` shows the format). Expose the app's state through `app_expect`.
- Then the device build, and its checks must pass.
- **Ask before installing on the FM-1.** Back up its saved data first (`fm1_backup.py`), and say what the install
  replaces.
- Only claim a build, test or install succeeded after running it and seeing it succeed. Report sizes (flash, RAM,
  pool) from the build output.

## First milestone

1. Set up the repo (layout above), with `platform/` fetched and the template building as Flurry.
2. FLURRY snow falls and plays notes on the beat, with the knobs, PRESET, SELECT, ALGO and PLAY working; then the
   other types, the wind, the drifts and the reverb.
3. Host scenarios for each, then the FM-1.

## Style

US spelling, plain sentences. Comments say why, not what. C99, `-Wall -Wextra -Werror` clean. Match fm1-base's
naming and density. Keep changes small and focused.
