# Flurry

### [➜ Install Flurry on your FM-1](https://substatica.github.io/flurry-fm1/install/)

From Chrome or Edge, with the FM-1 connected by USB. Also: [▶ the demo video](https://youtu.be/042SNccFRSY) · [the manual](https://substatica.github.io/flurry-fm1/manual/)
· [download the firmware](https://github.com/substatica/flurry-fm1/releases/latest)

A Christmas music box for snowy nights, for the M-VAVE FM-1. Snow falls over a cabin in the pines, a town or a
city, and each flake that lands plays a note, on the beat; where it lands picks the note. Twelve kinds of winter
weather, from fine powder and big flakes to sleet, hail and an ice fog of bowed strings, each with its own look and
voice. Six carol scales (JINGLE BELLS, SILENT NIGHT, O CHRISTMAS TREE, HURON CAROL, CAROL OF THE BELLS, UP ON THE
HOUSETOP), sleigh bells, wind chimes and footsteps crunching in the snow. The wind blows the flakes off pitch, the snow
piles up in drifts and muffles the sound, windows light up at dusk, and the day turns to night as it falls.

An app on [fm1-base](https://github.com/charlesvestal/fm1-base) and
[felucca-bsp](https://github.com/hugelton/felucca-bsp). GPL-3.0-only.

![Flurry at dusk: snow and wind swirls over a row of pines and a lit cabin, the sun setting on the right, SILENT NIGHT in the header](docs/card.png)

## Install

Install it from Chrome or Edge, with the FM-1 connected by USB: **[the installer](https://substatica.github.io/flurry-fm1/install/)**.
It replaces the firmware on the FM-1, and it can put M-VAVE's own firmware back. If the firmware you have now can back up
what it saved, back it up first. Or download the `.fwsc` from the [releases](https://github.com/substatica/flurry-fm1/releases)
and use fm1-base's command-line installer, `python3 tools/fm1_install.py flurry-VERSION.fwsc`.

- The manual: [on the site](https://substatica.github.io/flurry-fm1/manual/), or [app/docs/MANUAL.md](app/docs/MANUAL.md)
- The design and the budget: [docs/DESIGN.md](docs/DESIGN.md); sources and licences: [docs/SOURCES.md](docs/SOURCES.md)

## Build

The toolchain is Linux x86-64 (WSL on Windows):

    sh tools/fetch_platform.sh        # platform/: fm1-base and felucca-bsp at their pinned commits
    sh tools/build.sh                 # app/build/flurry.fwsc
    sh tools/build.sh --host          # the host simulator: app/build/host/flurry_host
    sh tests/run_tests.sh             # the engine and sky tests, then the host scenarios (app/tests/)

Install your own build with `python platform/fm1-base/tools/fm1_install.py app/build/flurry.fwsc`. Back up what the installed
firmware saved first, with `platform/fm1-base/tools/fm1_backup.py`, if it has backups.

M-VAVE and FM-1 are trademarks of their owners. Flurry is not affiliated with M-VAVE.
