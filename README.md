# Flurry

A generative snowfall music box for the M-VAVE FM-1. Weather falls across a night sky, and each flake or drop that
lands plays a note, on the beat; where it lands picks the note. Eight kinds of weather, from powder to hail and rain,
each with its own look and voice. The wind pushes the flakes off pitch, the snow piles up in drifts and muffles the
sound, rain melts it. Sleigh bells, footsteps and wind chimes if you want them, and six carol scales among the
usual ones.

An app on [fm1-base](https://github.com/charlesvestal/fm1-base) and
[felucca-bsp](https://github.com/hugelton/felucca-bsp). GPL-3.0-only.

- The manual: [app/docs/MANUAL.md](app/docs/MANUAL.md)
- The design and the budget: [docs/DESIGN.md](docs/DESIGN.md); sources and licences: [docs/SOURCES.md](docs/SOURCES.md)

## Build

The toolchain is Linux x86-64 (WSL on Windows):

    sh tools/fetch_platform.sh        # platform/: fm1-base and felucca-bsp at their pinned commits
    sh tools/build.sh                 # app/build/flurry.fwsc
    sh tools/build.sh --host          # the host simulator: app/build/host/flurry_host
    sh tests/run_tests.sh             # the engine and sky tests, then the host scenarios (app/tests/)

Install with `python platform/fm1-base/tools/fm1_install.py app/build/flurry.fwsc`. Back up what the installed
firmware saved first, with `platform/fm1-base/tools/fm1_backup.py`, if it has backups.

M-VAVE and FM-1 are trademarks of their owners. Flurry is not affiliated with M-VAVE.
