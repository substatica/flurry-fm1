# Flurry: design

Flurry is a generative snowfall music box for the M-VAVE FM-1, an app on fm1-base and felucca-bsp. Weather falls
across a night sky, and each flake or drop that lands plays a note. The brief is in `AGENTS.md`; this file records
what was decided and built, and the budget.

## 1. Decisions

| # | Decision | Date |
| --- | --- | --- |
| D1 | **Licence GPL-3.0-only.** No Bluetooth on JieLi's binary stacks, ever. | 2026-12-22 |
| D2 | **MIDI out over USB only, for now.** No Bluetooth in the build. A later Bluetooth MIDI out would use fm1-base's own stack (`ble_stack = "own"`, MPL-2.0). | 2026-12-22 |
| D3 | **Package identity `FM-1_225`** (dev `FM-1_22500`, releases `FM-1_225XXYYZZ`). Unused in The Firmware Hub's catalogue of 560 firmwares, 2026-12-22, and in every repository on this machine. A firmware answers the installer with its identity's first three digits, and fm1-base's tools take `FM-1_0` plus two digits for M-VAVE's stock firmware, so `FM-1_0x` was ruled out. | 2026-12-22 |
| D4 | **The name.** No other FM-1 firmware is called Flurry (searched 2026-12-22: The Firmware Hub, GitHub repositories and code, the web). Neighbours: [6❄7](https://github.com/sfrey/6snowflake7) (sfrey) has a form named "Flurry" and a music-box voice; [Snowfall](https://github.com/Arkazzae/snowfall) (Arkazzae), [Snow](https://github.com/Timqos/snow) (Timqos) and Noeulim ("snow lands ... the scene answers in notes") are snow-themed. | 2026-12-22 |
| D5 | **The look: minimal pixel art, cute but not childish.** A restrained night palette, one-pixel detail, no outlines or faces, no bright primaries. One warm accent: a cabin's lit window among the pines, its chimney smoke leaning with the wind (`SKY.wind_px`), its roof's snow following the drifts. | 2026-12-22 |
| D6 | **Atmosphere percussion**, each part off by default and set on FX's page: sleigh bells with a rhythm, footsteps in snow, wind chimes rung by the gusts. | 2026-12-22 |
| D7 | **Carol scales** beside the usual ones (section 4), on SEL's page (first on ALGO). | 2026-12-22 |
| D22 | **SCALE LOCK** (the owner: "let's add them both as settings, scale lock: off, white, full"; on SEL, beside the root and the scale: "why would it be on edit? it should be on SEL"). SEL's second page, K1 LOCK; SEL's K4 is shown as EVERY (CHANGE, short beside the page's 1/2): OFF (the keys chromatic, as before); WHITE (the white keys walk the scale from the root at C3..B3, the black keys silent); FULL (each key the scale's nearest note, a tie the lower). Both follow ROOT and SCALE. In FLR9's first spare byte (0, OFF, in every record written before); the record is unchanged. | 2026-12-23 |
| D21 | **A day and night cycle** (the owner: "the time of day transition when switched, and time should slowly change while the music plays", "a day night cycle, slow down during sunrise and sunset", "a time setting for auto which allows it to cycle"). TIME is NIGHT, DAWN, DAY, DUSK or AUTO (the default): a new time glides there; AUTO goes round about every 16 minutes while the snow falls, slowest at dawn and dusk. The setting's byte takes the fifth value; the record is unchanged. | 2026-12-23 |
| D20 | **The drone moves with no progression too** (the owner: "it should change on all modes, if there is no progression it should change on a random snow note 4 or 8 bars"). With CHORDS OFF or RANDOM, on a bar line every 4 or 8 bars (picked at random each time), it moves to a note the snow played since its last move, one picked at random among them. | 2026-12-23 |
| D19 | **CHORDS RANDOM** (the owner: "a random setting to chords so that the snow can integrate chords and single notes", RANDOM the default, "50% single notes, and 50% random chord", and "snow and lead should use the same option"). CHORDS is OFF, RANDOM, then the progressions; RANDOM has no progression: each landing and each lead key is a coin toss, its note alone or a random chord of the key's that holds it (two in five of them two notes). RANDOM is the default. A second SEL page with a SNOW setting came first and the owner turned it down: one knob, not a new setting. The settings record became FLR9 (48 bytes; FLR8's SNOW byte spare); older records are carried over with their progression moved one place on, past RANDOM. | 2026-12-23 |
| D18 | **The drone: long held notes and a chorus** (the owner: "it never sounds natural, the drone should just be very long held notes with a chorus perhaps"). No swells, no beating pairs, no glide: steady partials; a new chord root is a new note, rising over ~2.5 s while the last dies away; a stereo chorus above ~350 Hz. | 2026-12-22 |
| D17 | **Named sets** (the owner's ask, after the FM-1 firmwares' own typing: Felucca's name screen, the stock firmware's FX names; sources 10, 11). Up to 12 characters, upper case; the white keys type letters in pairs by multi-tap, the black keys edit (F# left, A# right, G# space, C# delete, D# numbers), K1 the cursor, K2 the character, K3 a random name; SAVE keeps, HOME cancels. An empty set asks for a name when saved; EDIT renames. The set's head became FLP2 (20 bytes, the name); FLP1 sets load unnamed. | 2026-12-22 |
| D16 | **A set keeps all the settings** (the owner's choice, over the sound's alone): saved with its first pattern, brought back by LOAD; the power-on settings stay SETTINGS' own. | 2026-12-22 |
| D15 | **LFO: sound shaping** (the owner's ask: "in lfo can we add some sound shaping tools?"). Two pages: SHAPE (K1 ATTACK OFF..2 s, K2 DECAY and K3 TONE 0.25..4x, K4 APPLY ALL, SNOW, KEYS, LEAD, BASS) and LFO (K1 RATE 1/16..4 bars, synced to the clock, K2 DEPTH, K3 TARGET PITCH, VOLUME, BRIGHT, PAN, K4 WAVE SINE, TRIANGLE, SQUARE, RANDOM). The settings record became FLR7 (44 bytes); FLR6 and older are carried over. | 2026-12-22 |
| D14 | **Four patterns, a metronome, a count-in and sets** (the owner's asks): SEQ has two pages, K1 PATTERN (1..4; picked while a loop plays, it is queued to the end of that time round), K2 LENGTH, K3 QUANTIZE, K4 LEVEL; then K1 METRO (OFF, 5..100%), K2 COUNT-IN (OFF, 2, 4, 8 beats), K3 CLEAR. A stronger look while recording: the top line red, flashing on the beats, the place big, the bars left, the keys' lights on the beats. SAVE opens a screen: the settings, or the four patterns as one of eight sets in the flash. The settings record became FLR6 (36 bytes, FLR5's two spare bytes); FLR5 and older are carried over. | 2026-12-22 |
| D13 | **A simple key looper** (the owner's ask): REC records the keys (from the first note, on the nearest beat, LENGTH bars or to the bar line at REC), loops, and overdubs; SEQ opens its page: K1 LENGTH (1, 2, 4, 8 bars, AUTO: to REC, at most 32), K2 QUANTIZE (OFF, 1/16, 1/8), K3 LEVEL (to MUTE), K4 CLEAR. The loop is not saved; its settings are. The settings record became FLR5 (36 bytes); FLR4 and older are carried over. MIDI channel 4. | 2026-12-22 |
| D12 | **A drone and a crunch lead** (the owner's asks): ENV's K3 DRONE (SHIMMER, HALO, HOLLOW, DEEP, ABYSS) and K4 LEVEL (OFF first); EDIT's second page, K1 LEAD (WEATHER, CRUNCH: footsteps in snow at a pitch). The settings record became FLR4 (32 bytes); FLR3 and older are carried over. | 2026-12-22 |
| D11 | **SELECT and ALGO are live effects** (the owner's choice): SELECT a filter on the instruments (low-pass left, high-pass right, open in the middle), ALGO the wind's speed by hand, "so a full turn is a loud gust". Neither is saved. The root and scale stay on SEL's page. | 2026-12-22 |
| D10 | **EDIT, the keyboard page**: K1 SPLIT (OFF, or A3..C5: below it the bass, an octave down, MIDI channel 3; from it up the lead, channel 2), K2 LATCH (OFF, BASS, LEAD, BOTH), K3 the BASS sound (SUB, WARM, PLUCK, FM, BOWED), K4 SNOW (the landings play the weather's voice or the bass sound, two octaves down). **GLO, the levels page**: K1 LEAD, K2 BASS, K3 SNOW, K4 VELOCITY (80% is unity gain). | 2026-12-22 |
| D9 | **ENV opens a scene page**: K1 SETTING (FOREST, CABIN, TOWN, CITY, TROPICAL), K2 TIME (NIGHT, DAWN, DAY, DUSK). Pictures only; `app/scene.c`. | 2026-12-22 |
| D8 | **SEL opens a key and chords page**: K1 ROOT, K2 SCALE, K3 CHORDS (OFF, or a progression the landings follow), K4 CHANGE (bars a chord). The owner chose a progression over a fixed chord, chords on each landing, or chords on the keys. | 2026-12-22 |

## 2. How a note is timed

The render owns the clock (`dsp/engine.c`). It counts steps, a sixteenth note each, at the tempo, and publishes where
it is once a block (`eng_clock_q12`). The sky (`sky.c`, run from `app_frame`) spawns flakes on its weather's grid,
and each falls for a whole number of grid steps. One step before a flake lands, the sky predicts where it lands (its
drift, the wind, its sway), sends the note for that step through the single-producer, single-consumer queue, and
glides the flake to that place. The engine keeps the note until its step and starts it on the step's first sample.
So landings fall on the beat whatever the frame rate, and the wind changes a note's pitch but never its timing. The
host checks `expect offset 0` and `expect late 0`; `tests/engine_test.c` checks the starting sample.

The landing's x picks a degree of the scale, low notes on the left, across two octaves and one note. Off-screen
landings are silent. Graupel and hail bounce: each touch is a quieter note a step or two later.

## 3. The weather

| PRESET | Grid | Falls (steps) | Look | Ground | Voice |
| --- | --- | --- | --- | --- | --- |
| POWDER | 8th | 16..24 | dense, tiny points | builds slowly | celesta pings, high |
| FLURRY (default) | 8th | 12..20 | sparse six-armed flakes | builds | music-box tines |
| WET SNOW | quarter | 12..20 | heavy clumps | builds fast | low, soft mallets |
| GRAUPEL | 8th | 6..10 | pellets, three bounces | builds a little | glassy plinks, one per bounce |
| SLEET | 16th | 6..9 | slanted streaks and pellets | a little, melts | noisy ticks and notes |
| HAIL | 8th | 4..8 | white balls, two high bounces | a little | glass and wood, louder |
| FREEZING RAIN | 8th | 5..8 | streaks that freeze where they land | glazes it with ice | an iced harp, plucked (FM) |
| RAIN | 16th | 4..6 | streaks, ripples | melts the drifts and the glaze | short plucks |
| ICE FOG | quarter | 4..6 | slow, pale pellets; 40 far flakes | builds | bowed strings, slow swell (subtractive) |
| BLIZZARD | 8th | 2..3, density 3.0 | driven flakes; 96 far streaks | builds | violin, soft (subtractive) |
| SNOW SQUALL | 8th | 3..5, density 2.2 | bursts of flakes; 72 far streaks | builds | pizzicato, soft (subtractive) |
| DIAMOND DUST | 16th | 6..9 | few flakes; 48 far glints | builds a little | hollow pulse synth (subtractive) |

The first eight weathers were all struck FM sounds, which the owner heard as "everything glass and kalimba", and
asked for strings, stabby freezing rain and more synth variety. FREEZING RAIN moved from held notes on the quarter to
short notes on the eighth: first a subtractive saw stab, which the owner heard as too synthy against the rest, then
an FM pluck (the modulator at the note, index 2.4 falling in 22 ms: a bright snap that mellows like a plucked
string, a second carrier 5 cents up for an icy shimmer). Four weathers were added. Their voices are **subtractive** (`SDEF` in `dsp/engine.c`, one row
per voice kind, 0 = FM): two polyBLEP saws or pulses detuned by a few cents (polyBLEP is the textbook band-limited step
correction, written here from its definition; no code taken), into a Chamberlin state-variable low-pass with
resonance `q`, its cutoff `fc_key` times the note plus `fc_env` times an envelope that falls with `fc_tau` (the
pluck's "stab"), its key scaled by velocity; then the `VDEF` amplitude envelope and noise burst, as for FM. ICE FOG
and BLIZZARD add delayed vibrato (5.2 Hz / 10 cents after 0.35 s; 6 Hz / 18 cents after 0.18 s). The pulse synth
(DIAMOND DUST) runs at 28% width. ICE FOG had two saws 9 cents apart; on a held note they beat at ~1.4 Hz (slower
lower down) and the harmonics nulled in turn, a 30 dB swing the owner heard as a siren: it is one saw now (3 dB).

**Dense skies.** The owner suggested a dense sky could work if the total notes sounding are limited and most are
soft. BLIZZARD and SNOW SQUALL (`SKY_SOFT`) land five in six at velocity 22..43 and one in six at 84..113. In the
engine a landing may take a free voice only while fewer than `LAND_MAX` (10) landing voices sound; past that it takes
the quietest landing voice, so the keys always keep six voices (`test_land_cap` in `tests/engine_test.c`). The far
flakes (`SKY_FAR_N`, up to 96) are silent depth: they move with `FAR_SPEED` and `FAR_WIND` per weather and never land.
Rendered in the host (`tests/weathers.txt`, rms / peak dBFS): FREEZING RAIN -39.2 / -26.1 (the harp), ICE FOG -34.1 / -19.8,
BLIZZARD -34.0 / -18.5, SNOW SQUALL -39.1 / -20.8 (its gain raised from 0.75 to 1.1 after -42.7), DIAMOND DUST
-30.9 / -16.1; the struck weathers run -43.3 (GRAUPEL) to -25.5 (FLURRY).

Every struck voice is 2-operator FM with a band-passed noise burst (`VDEF` in `dsp/engine.c`). Sixteen voices; a new
note takes a free one, else the quietest. The rain's types add a hiss band (about 250 Hz..2.5 kHz), with a level
that drifts on its own slow clock (a new target every 4..10 s, 15..100%), so it is never a steady wash. The wind
blows in gusts (below; at first it held at 55..77% at CALM and BREEZE, which the owner heard as constant noise in
SLEET, and then it still eased between uniform random targets, which the owner heard as constant noise too). SLEET's own hiss and its ticks' noise were also
lowered. Deep snow muffles everything a little
(two one-pole low-passes, 14 kHz down to about 2.6 kHz).

**The ground** is a covering, not a bank. Each landing adds its weather's snow over 11 columns, less the deeper the
snow already is (`1 - depth / DRIFT_MAX`, 10 px). Snow deeper than 6 px settles back toward 6 px at 1% a second,
playing or stopped, so the depth levels off and stays when the sky stops. Simulated for ten minutes at 84 BPM
(AMOUNT 50% / 100%, mean / deepest px): POWDER 7.6 / 8.2 and 8.3 / 8.7, FLURRY 7.1 / 8.3 and 7.8 / 8.3, WET SNOW
6.7 / 7.4 and 7.2 / 8.3, GRAUPEL 4.7 / 6.5 and 6.6 / 7.0, HAIL 2.6 / 3.7 and 4.4 / 5.4, SLEET under 0.2. The first
build capped it at 48 px and settled only above 20 px, so it reached 30..46 px in ten minutes, a quarter of the
sky. The muffle follows the mean depth over `DRIFT_MAX`.

**WIND (K3)** rests on CALM, BREEZE, GUSTY, GALE and BLIZZARD, with breakpoint tables between them: the mean push,
the gusts' depth and pace, the wind's base and lift, the whistle's level, and how far it pushes a note off pitch.

The wind's sound follows Farnell's model (*Designing Sound*, Practical 18; SOURCES #8; read, no code taken). One
speed W (0..1) drives everything, computed in `sky.c` each frame:
- **Gusts** are events, about every 2.6 s (BLIZZARD) to 9 s (CALM), a wait now and then doubled into a lull. Each
  rises in 0.5..1.5 s (a smoothstep), dies away over 0.35..0.75 of the period plus 0.8 s (squared), and peaks at
  0.3..1. Three at most overlap; their sum, clipped to 1, is `SKY.gust`, which also moves the flakes and rings the
  chimes.
- **The flutter** (Farnell's squall): white noise smoothed twice at about 3 Hz, scaling the gusts by up to ±80%, so it
  is heard only inside a gust.
- **W** = base × a slow drift (0.5..1.5, a new target every 6..14 s) + lift × gusts × (1 + 0.8 flutter). Base 0.02,
  0.08, 0.15, 0.25, 0.35 and lift 0.12, 0.32, 0.50, 0.62, 0.65 at the five stops, so a gust peaks near the old bed's
  loudest at each stop.

The engine (`air_render`) hears W lagged 0.12 s on the left, 0.4 s on the right and 0.9 s by the whistle (Farnell
delays the control the same way), so a gust crosses the scene. The bed is white noise through a band-pass (Chamberlin,
damping 0.5, Q 2) whose center is 300 + 1400·W Hz, with a tenth of its low-pass, at 0.65·W²: a lull is nearly quiet,
a gust bright and airy (at first 180 + 900·W Hz with half its low-pass, which the owner heard as waves). The whistle
is hollow: two breathy band-passes (damping 0.035 and 0.03, Q ~30) at a note of the key, C4..B4, and the octave above
at 0.4, at its stop's level × W² (the levels 0.1, 0.35, 0.55, 0.75, 0.9 from CALM: a whistle from BREEZE up; at first
one pure Q 83 tone an octave higher, 0 below GUSTY and ~12 dB under the bed). In the host the whistle's two bands carry
~25% of the wind's sound at GUSTY and up to 40% in a BLIZZARD's gusts. It
takes a gust's new note only while it is all but silent (level below 0.002) and never moves while heard: at first
it glided to each new note and bent up 6% with W, which the owner heard in FREEZING RAIN as a siren. Rendered in the host with PLAY off, GUSTY swings
about 20 dB between a lull (−72 dBFS) and a gust (−47), and BLIZZARD between −62 and −37. Coefficients and levels are
set once a block, the levels ramped across it.

**A gust by hand (ALGO, D11).** Each detent adds 0.06 to a push (0..1; ~17 detents, under a turn, is a full gust),
turning back takes it away; it holds 300 ms after the last turn up, then falls at 0.5 a second. The sky lifts W toward
1 by 0.9 x push (with a little of the flutter), takes the larger of the gusts and the push as `SKY.gust` (the flakes,
the chimes), and raises the whistle to at least 0.6 x push. The engine's lags were shortened to 0.06 / 0.25 / 0.6 s so
the push answers the hand. In the host, a full turn at CALM takes the wind from −98 to −38 dBFS.

**The wind's wisps** (the owner's ask: "translucent swirly wind shapes"). `scene_wind` in `app/scene.c`, drawn after
the ground and before the flakes: up to 7 wisps, each a wave that flattens toward its tail (1.5..4.5 px high, 30..80
px long, two or three pixels deep) with a tightening spiral curl at its head (radius 4..9 px, growing as it ages),
blown along at 1.3 x the wind (at least 25 px/s), living 1.8..4 s with a fade in and out. New ones come at
4 g² (0.4 + 0.6 m) + 0.2 m a second (g `SKY.gust`, so ALGO's push too; m the mean wind / 70 px/s): none in a calm.
gfx.c has no blending and its canvas is not the app's to read, so "translucent" is an ordered dither (4x4 Bayer): a
pixel only where the wisp's density beats the matrix there, the scene showing between, in the sky's color at that
row paled toward white (`wisp_row`, 2/5 at night, 3/5 by day). `basic.txt` checks `wisps` after a gust by hand.

**The drone (ENV, D12, D18).** `drone_render`, not a voice, so it takes none of the 16 from the snow. It plays long
held notes on the chord's root (C2..B2, `sky_chord_pc`; the key's root with no progression), each up to six sine
partials (the voices' sine table) at steady levels: SHIMMER 8, 12, 16 and 24 times the root; HALO 2, 4, 6 and 8 (airy
fifths); HOLLOW odd harmonics of 2, an open fifth and the root; DEEP the root and three overtones; ABYSS a sub-octave,
the root, a fifth and a steady rumble (noise low-passed twice at ~90 Hz). A new root takes the quietest of three note
places: it rises (time constant 0.8 s, 95% in 2.4 s) while the last dies away (1.0 s, -40 dB in 4.6 s), so a chord
change is a slow crossfade between two held notes, never a slide. The notes' mono sum goes through a stereo chorus: a
1,024-sample delay line read at 12 ms ± 3.5 ms by two taps swept in opposite phase at 0.21 Hz, one a side, linearly
interpolated, 0.6 wet over 0.8 dry (the string machines' and the Juno-60's stereo chorus). Only above a crossover of
two one-pole low-passes at 350 Hz: below it a delayed, swept copy of a low sine cancels it by turns, and the first
version wobbled DEEP and ABYSS 5-10 dB for seconds at a time, so the lows go past the chorus, dry. The first drone
(per-partial swells, detuned pairs, a 1.2 s glide) was not natural, the owner said. Measured in the host
(`tests/drone.txt`, chords changing every bar, level 80, 12 s each; the wind included), RMS and width (L-R over L+R),
old then new: SHIMMER -36.0/0.38, -34.8/0.44 dBFS; HALO -35.4/0.35, -34.3/0.45; HOLLOW -35.6/0.31, -33.9/0.39; DEEP
-34.8/0.31, -32.4/0.40; ABYSS -33.9/0.24, -32.6/0.21. Over quarter seconds, DEEP now holds within ±1 dB while a note
sustains. A new character fades the old out over 0.4 s and itself in over 0.8 s; the level is GLO's curve ((v/80)^2)
and goes to 0 while the sky is stopped. It runs before the filter, so SELECT, the muffle and the reverb shape it. Its
time is HOME's DRONE. Its note (`sky_drone_pc`): with a progression, the chord's root; with none (OFF, RANDOM; D20),
a snow note: each landing (not a bounce) may become the next one, kept by reservoir sampling (the n-th since the last
move replaces the pick with chance 1/n, so each is as likely), and on a bar line 4 or 8 bars after the last move,
picked at random, the drone moves to it (no landings: it stays). It starts on the key's root at PLAY. The drone's
picks use a generator of their own, so the sky's sequence (and its tests) stay as they were. `tests/drone.txt`: with
RANDOM and the snow on, the drone moved 3 times in 60 s at 84 BPM.

**SCALE LOCK (SEL's second page, D22).** `key_pitch` gives a key's note: OFF its own (53 + key + the octave);
WHITE `sky_scale_step` (the w-th white key the scale's w-th note above the root at C3..B3, octaves on), a black key -1
(it starts nothing, and its light stays dark while pressed: `keys_silent`); FULL `sky_scale_snap` (the scale's
nearest note, each degree tried an octave either way; a tie, the lower). The bass's keys are the same an octave down;
the chords, the loop and MIDI take the note as played. A landing lights the white key that plays its note (or its
pitch class) on WHITE, the key at its pitch on FULL (a scale note snaps to itself). A change of the lock, or of the root or the scale
while it is on, restarts held keys on their new notes (`keys_release_all`; a key's off is for the note it started,
so none is left on). `tests/lock.txt` checks the notes of each, the black keys
silent, a held key through a change, and the root moving them.

**The crunch lead (EDIT's second page, D12).** `crunch_run`, a voice kind of its own (VX_CRUNCH) in the pool: FX's
STEPS footstep, played from the keys. Crackles as STEPS' (a chance of 22/256 a sample, ~3,800 a second, each a random
height squared; Cook's PhISEM, SOURCES #9) through a broad band-pass at 1.0..1.7 kHz (damping 1.4) with a soft body of
low-passed noise; the step: the heel (0.35..1 by velocity), the toe 80..130 ms later with 0.7 of it, dying away over
0.15..0.2 s, its onset smoothed over 8 ms. The pitch is a colour: the same crackles through a gentle band-pass at
the note (damping 0.12, Q ~8), scaled by the root of 262 Hz / the pitch (its output grows as the root of the pitch),
at about 0.6 of the crunch. Held, the step rests at 12%. Its spectral centroid is ~2.3 kHz. At first (`CR_OUT` 3.3) a step's first 300 ms
were within ~1 dB of a FLURRY key's, but its crackles peaked ~10 dB over the key's (-14 against -23 dBFS) with no
reverb to soften them, and the owner heard it too loud; at 1.6 it runs ~6 dB under in rms, its peaks ~5 dB over. The first version (a resonator at the note ringing 0.12 s on a 60 ms
step, PhISEM's 800 Hz Crunch resonator under it) the owner heard as a bongo. The footsteps (CRUNCH and FX's STEPS)
play into a dry bus, filtered and muffled with the rest and added after the reverb, none of it into it (`DRY_SEND`
0): through the reverb, the owner heard too much of it on them, then asked for none at 30%. The footer shows 1/2 and 2/2 on EDIT's
two pages, and the screen reader says which.

**The instruments' filter (SELECT, D11).** `filter_render` runs on the voices and the percussion before the muffle:
the reverb hears the instruments filtered, and the wind and the hiss, added after the filter, pass untouched. A resonant state-variable filter in Simper's trapezoidal form (k 0.8, Q 1.25):
a low-pass from 18 kHz down to 140 Hz left of center, a high-pass from 20 Hz up to 3.9 kHz right of it, log sweeps
over 20 detents a side, the setting gliding ~10 ms, coefficients every 32 samples. It fades in over the first eighth
of a side, so crossing OPEN does not click, and is skipped (its state cleared) when open. In the host, at 80% low-pass
(370 Hz) the band 800..1600 Hz falls 30 dB.

## 4. Scales (SEL's page)

Six usual scales and six carols. A carol's scale is the set of notes its melody uses, transposed to the root
(SEL's K1). All six melodies are public domain. **Check these by ear**: they were worked out from memory of the
melodies, not from a score.

| Scale | Semitones | From |
| --- | --- | --- |
| MAJOR PENTA | 0 2 4 7 9 | |
| MINOR PENTA | 0 3 5 7 10 | |
| MAJOR | 0 2 4 5 7 9 11 | |
| DORIAN | 0 2 3 5 7 9 10 | |
| LYDIAN | 0 2 4 6 7 9 11 | |
| MINOR | 0 2 3 5 7 8 10 | |
| JINGLE BELLS | 0 2 4 5 7 | the chorus: do re mi fa sol |
| SILENT NIGHT | 0 2 4 7 9 11 | every line but the last, which adds fa |
| O CHRISTMAS TREE | 0 2 4 5 7 11 | the opening phrase; its middle adds la |
| HURON CAROL | 0 2 3 5 7 10 | minor without its sixth, between Dorian and Aeolian |
| CAROL OF THE BELLS | 0 2 3 5 7 | the ostinato (♭3 2 ♭3 1) and its echo a fifth up (5 4 5 ♭3): the minor pentachord, JINGLE BELLS' twin in minor |
| UP ON THE HOUSETOP | 0 2 4 5 7 9 | major without ti |

### Chords (SEL's page)

CHORDS is OFF (the whole scale) or one of seven progressions, written as each chord's degree: 1-4, 1-5-6-4,
1-6-4-5, 1-4-6-5, 6-4-1-5, 1-6-2-5, 1-3-4-5. A chord is the triad on that degree of the scale's parent, the
seven-note scale it comes from (`PARENT` in `sky.c`: MAJOR for the major pentatonic, JINGLE BELLS, SILENT NIGHT, O
CHRISTMAS TREE and UP ON THE HOUSETOP; MINOR for the minor pentatonic, HURON CAROL and CAROL OF THE BELLS; the
modes their own): its root, third and fifth. So a chord may bring in a note the scale leaves out (IV in a C major
pentatonic is F A C), which is what makes the changes heard; in minor 3, 6 and 7 are the flat ones. At first a
chord was the scale's own degrees r, r + 2 and r + 4, the root the scale's note nearest the degree: in a pentatonic
that gave I as C E A and IV as E A D, nearly the same notes, and the owner heard little difference. A landing's x
picks among the chord's notes over the same two octaves (`notes_now`), so the notes still rise left to right. The
chord is the one at the step it lands on. The chimes pick from the chord as well. A chord lasts CHANGE's 1, 2, 4 or
8 bars (16 steps a bar). The progression starts on the bar PLAY starts it in (`SKY.prog_t0`), so chord changes fall
on bar lines, with the percussion. As each chord begins, its root sounds once in the bass (C2..B2, velocity 65, EDIT's
BASS sound, GLO's BASS level; a landing's note, so it fades by itself): the landings alone, one note at a time, hardly
said which chord it was. That was still one note at a time, and the owner said what CHORDS means: "each key, or snow
flake should play a chord based on the note". So with a progression on, a landing plays the chord playing now from its
note up (`voicing`: the chord's next two notes above it, a close triad or an inversion; a bounce plays its note), and a
lead key the key's own triad on its note (`sky_triad`: the parent scale's triad on that degree; a note outside it, a
major triad); the bass keys, the snow on BASS and CRUNCH stay single. An event's `d` carries the chord
(`ENG_CHORD(third, fifth)`, semitones above), and the engine starts the three voices together, the other two at 4/5 of
the velocity and 0.2 to either side; each keeps the first note as its own (`voice_start`'s `semi` sets the pitch), so
a key's or the loop's off ends its own chord whole, whatever other chords share its notes. MIDI sends all three (the
landings' with their gate; a key's and the loop's ons and offs together), and the looper keeps each note's chord.
CHORDS RANDOM (D19, `PROG_RANDOM`, the default; a progression of length 0, so no chord, no bass root and the whole
scale): `sky_chord_random`, for a landing and for a lead key alike, tosses a coin (the sky's own generator): one side
the note alone, the other a chord on it, one of the parent scale's triads that hold the note (the note its root, third
or fifth, so an inversion from the note up), picked at random; and two in five of those two notes, the note and one of
the voicing's other two (`ENG_CHORD(i, 0)`: the engine and MIDI start two notes for a chord with no second interval).
So the snowfall is half melody, half harmony, the chords varied in weight: a line with chords falling into it rather
than a wall of triads. `SKY.chorded` and `SKY.dyads` count the landings'; in the host's `chords.txt` five keys held
together sounded 7 voices. FLURRY plays 3.2 dB louder with a chord on every landing (rms -23.5 against -26.7 dBFS). `test_key_chords` and `app/tests/chords.txt`
check the chords' voices held and ended. `test_chords` checks every scale with every progression: no note outside its chord (a landing's chord's three notes too, close; every landing a chord), and with RANDOM no progression and 30..70% of the landings chords, some of them two notes; a root
on each chord's first step and in the bass, the chords move on, the notes rise. The settings keep CHORDS and CHANGE in the two bytes that were spare, so the
record's size and magic are the same. An older record loads with OFF and 1 bar.

CAROL OF THE BELLS was natural minor at first, the same notes as MINOR; it is now the ostinato's own five notes.
Open: each carol could also carry its opening motif, for the chimes to quote now and then.

## 5. Percussion (FX's page)

| Knob | Does |
| --- | --- |
| K1 BELLS | sleigh bells' level, OFF at 0: each hit a shake of 3..7 small jingles (three inharmonic partials each, a click) spread over ~25 ms |
| K2 RHYTHM | QUARTERS, EIGHTHS, GALLOP (the beat and its last two sixteenths), SHAKE (every sixteenth, swelling on the beat) |
| K3 STEPS | footsteps in snow, a half note apart, left and right, OFF at 0: crackles through a band-pass over a soft body |
| K4 CHIMES | wind chimes in the key, OFF at 0: rung more often as the gusts rise |

The percussion plays only while the sky does, and is scheduled a step ahead like the landings.

## 6. Controls

PRESET the weather; SELECT the instruments' filter and ALGO a gust by hand (D11); K1..K4 the page's knobs (the sky: TEMPO 40..180 BPM, AMOUNT,
WIND, SPACE; FX's page: above; SEL's page: ROOT, SCALE, CHORDS, CHANGE (shown as EVERY), then LOCK); FX the percussion page and SEL the key
and chords page, each pressed again or HOME back; the keys play along in the weather's
voice (MIDI channel 2), OCT- / OCT+ their octave; REC and SEQ the looper (below); PLAY starts or stops the sky (stopped: nothing falls, every note
and MIDI note is let go, the ground stays); SAVE opens its screen (the settings and the sets, below); MASTER the volume. Landings and chimes go out on
MIDI channel 1, each with its note-off ~120 ms later.

**The looper (D13, D14).** In `app.c`. Each key's note is an on event and an off event (512 a pattern, 8 KB, four
patterns in the pool: `loop_pool`; 256 notes each),
their times in the engine's clock (steps x 4096) from the loop's start, `t` in 0..len-1. A take starts on the beat
nearest its first note; quantizing moves an on to the nearest 1/16 or 1/8 and its off by the same amount, so a note
keeps its length (at least a quarter step; at most the loop less that). Playback runs in `input()`, which the main
loop calls between frames too: each pass plays the events the clock has passed since the last, offs before ons,
wrapping at the end (`loop.t0` moves on a loop each time round, so the clock's wrap never matters). That is a block
(~3 ms) late at worst while no frame draws, as the keys are. The engine keeps the loop's notes apart from the keys'
(`EV_LOOP_ON` / `EV_LOOP_OFF`; a voice's `held` is 1 for a key, 2 for the loop, and an off ends only its own), so a
key held on the loop's note is never cut by it, nor the other way. In the loop an off ends only the note its own on
started (`pair`), so a note the loop starts again is not cut by the last one's off. Two flags keep the hands and
the loop from doubling: an on recorded ahead of the place playing is skipped that time round (`skip`), and an on
whose key is still down is not played (`open`). A key still down when a take ends goes on into the loop until it is let go (at
first its note was cut at the take's end); PLAY off ends them there. REC during a take ends it at the bar line,
or up to a beat after one at that line (`cut`: the loop goes on from where the clock is, what lies behind not played
late). The owner found it hard to tell how much of a take was left: the top line now shows bar.beat/bars (redrawn on
each beat) over a line filled beat by beat, and REC's light goes out briefly on each beat and longer on each bar
while recording, flashing at each loop's start while it plays. PLAY off ends the loop's notes; PLAY on starts it from its top on the next step. `tests/looper.txt`
checks the take, the loop, a key held over the loop's same note, a key held across the take's end, overdub, PLAY,
MUTE, ending at the bar and CLEAR while sounding, with no note left on (`held 0`); its MIDI on channel 4 balances,
and two bars at 84 BPM repeat 5,712 ms apart (5,714 expected).

**Patterns (D14).** `loop.ev` points at the playing pattern's events; the others' counts and lengths wait in
`loop.keep`. PATTERN while the loop goes round (REC, LOOP, DUB, the snowfall on) only sets `loop.next`; `loop_tick`
switches at the time round's end (`loop_switch`: keys still down end there in the old pattern, its notes end, the
new one plays from that same clock, so the change is on time; an empty one stops the loop). A take whose length is
reached with a pattern queued is kept and the queued one follows. Otherwise PATTERN switches at once (a pattern
with notes starts on the next step; waiting for a take, the take goes into an empty one). PLAY's stop takes a queued
pattern at once. `tests/looper.txt` checks the queue, the switch at the boundary, an empty pattern stopping it with
nothing left sounding, and the switch while stopped.

**The metronome and the count-in (D14).** The owner found the take's place hard to follow, and asked for a stronger
metronome and look. `loop_click` sets an `EV_PERC` `PERC_CLICK` for the next step whenever a beat begins there (a
step ahead, as the sky's notes are, so it lands on the sample), while the looper waits, counts in, records or
overdubs; the beats are counted from the take's start (`loop.t0`), and while waiting for the first note from the
clock's own beats, which the take's start is snapped to. The engine's tick is a sine with a fast decay (1,760 Hz,
30 ms on a bar's first beat, 1,175 Hz, 20 ms on the others), its level METRO's, mixed after the reverb, the muffle
and the filter, so none of them blur it, and not sent over MIDI. COUNT-IN (`LP_COUNT`) sets `t0` that many beats
after the next beat at least a step away, and the take starts there (`loop_rec_go`); a note in the count's last half
beat starts it on time with that note at its start, earlier ones are only played. The header while ticking
(`draw_rec_header`) is red, a brighter red on a beat's first step and brighter still on a bar's, and is redrawn each
step; the keys' lights show the same beat (all at half on a beat, full on a bar's first).

**The sets (D14).** SAVE's screen is drawn over the sky (which goes on, not drawn) by `draw_save`, the knobs' footer
by `draw_footer` with the screen's names. A set is four store objects (`OBJ_PAT0` + set x 4 + pattern: 32, a sector
pair each, 0x97000..0xD6FFF in the data area, below the panel's 0xDC000), each a head (`FLP1`, bars, notes) and 8
bytes a note: its on time and its length in 256ths of a step (32 bars fit 16 bits), note, velocity, kind and chord.
`pat_pack` pairs each on with its off; a note still held is left out. The first pattern's object also keeps the
settings record after its notes (the head's `set_len` bytes: the owner chose all the settings over the sound's
alone); loading a set puts it through `settings_take`, the same carrying over and checks as the store's record (so a
set from an older release loads its settings as they would carry over; a damaged copy leaves the settings as they
are), then sends them to the engine, releases the keys (held ones sound again as now) and marks the settings changed
against the power-on ones. A set saved before this (`set_len` 0) loads its notes alone. `pat_unpack` checks everything (a record of
another firmware's, or one a computer wrote, loads as empty rather than wrong) and rebuilds the pairs. Saving over a
set, loading over a looper that holds notes, and deleting each ask first; the answer must come 0.4 s after the
question at least, so the same turn going on is not taken for it, and a knob that closed the screen is ignored for
0.6 s after. Each object's save erases a sector, so a set's save silences the sound for four windows of 8-17 ms
(fm1-base's store; its sliced erase was not turned on). The companion lists the sets' objects as files
(`set1-pattern1` and on), so a computer can back them up. `tests/looper.txt` saves, reloads after a CLEAR, replaces,
reloads after a reboot and deletes.

**Names (D17).** The head became `FLP2`: `pat_head_t` (magic, bars, `set_len`, notes, a 12-byte name, upper case,
0-padded), 20 bytes; `pat_read` converts an `FLP1` head (8 bytes) on load, so older sets load unnamed. Only the first
pattern's head carries the name; `save_scan` reads it for the list, and `name_clean` makes anything not in the name's
characters a space. The name screen (`nm`, `draw_name`) takes the keys while it is open: they play no notes, the
looper's take is untouched, and a held key is stopped when it opens. White keys type letters in pairs by multi-tap
(the same key again within 0.8 s the pair's next, `NM_ABC`), or digits and signs one a key (`NM_NUM`, D# switches);
the black keys edit. A random name is an adjective and a noun from two lists of 16 (`NM_ADJ`, `NM_NOUN`). Saving an
empty set opens it with a random name; SAVE on a used set replaces and keeps the name; EDIT renames (`set_rename`
rewrites the first pattern's object with the new head). The firmware has no C library's string calls, so the app has
three small ones of its own (`nm_strlen`, `nm_strchr`, `nm_memmove`). `tests/looper.txt` names a set by the keys,
renames it, checks no key sounds while naming, and checks the name after a reboot.

**Shaping and the LFO (D15).** In the engine, for the voices whose part is in `P_SH_PARTS` (a voice's `shaped`;
never the chimes, the crunch lead or the drone). SHAPE works when a voice starts: the attack is the longer of the
voice's own and `P_SH_ATT` (the knob squared, to 2 s), the decay's and release's times are multiplied by `P_SH_DEC`
and the FM index (or a subtractive voice's cutoff) by `P_SH_TONE` (both 2^((knob - 50) / 25): 0.25..4, the index
still at most 3 radians, inside an int32), and a slow attack scales the strike's noise by 0.02 s / attack. The LFO
works on the voices sounding: `lfo_piece` reads its phase from the clock (`E.step % steps + E.frac`, a power of two
steps a cycle, so every cycle starts on a step and the bars' first), at each piece's start and end (a piece never
crosses a step). PITCH and BRIGHT are set once a piece (at most a step: ~180 ms at 84 BPM, and a block, 5.8 ms, in
practice), as a multiplier of the phase steps (+-50 cents) or of the index and cutoff (+-1.5 octaves); VOLUME and PAN
ramp the voice's two gains sample by sample through each run (`lfo_run_t`), from the value at its start to the value
at its end, so nothing steps. SQUARE is a triangle times 3, clipped, and RANDOM a smoothstep from one cycle's hashed
value to the next's, so no wave jumps and VOLUME and PAN never click. PAN only makes one side quieter, never the other
louder. `tests/shape.txt` records one key each way; measured: ATTACK 0.5 s moves the peak from 10 to 500 ms (the
first 30 ms 29 dB down); DECAY 1.94x leaves the tail 1 s after the release 12 dB louder; TONE 0.51x moves the
spectral centroid from 3,497 to 737 Hz; VOLUME at 1/4 and 100% swings the held note from -33 dB to below -75; PITCH
at 1/16 moves it about +-50 cents (the plain note +-3, as measured). Nothing is left held (`held 0`, `voices 0`), and
the settings survive a save and a restart.

**The boot (the owner's ask: FLURRY, some snow falling, wind swirling).** fm1-base's `APP_SPLASH` hook draws one
screen before `app_init` (`app_splash`): the name in `FONT_L` over a night gradient, with the intro's snow. The boot
is not held up for an animation: the app's first frames go on with it for `INTRO_MS` (3.2 s), over the real sky,
with the header and footer left blank. The snow is the intro's own, without state (each flake's place follows from
its number and the time, half behind the name and half in front, carried by the wind), and a soft gust (ALGO's at
`INTRO_GUST` 0.3, held 0.6 s, then dying away) blows through, heard too: at first 0.85 held 1.2 s, which peaked at
-36 dBFS with the whistle in it before the music began, and the owner heard it as too aggressive; now -56 dBFS; `scene_wisps_burst` starts four swirls about the name at once, as
the scene's own come in only slowly. Over its last 0.7 s the name and the snow fade into the sky. Any key, button or
knob ends it (`intro_end`), so the tests that turn a knob at once are not changed by it; `expect intro` checks it.

## 7. The budget

Measured by `tools/build.sh`, 2026-12-22:

| | Used | Of |
| --- | --- | --- |
| Flash (app.bin) | 184,524 B | 581 KB (594,944 B) |
| RAM `.data` + `.bss` | 60,360 B | 98,304 B |
| RAM code `.ram_text` | 3,408 B | 32,768 B |
| Pool | 156,828 B | 344,064 B |

The pool's big buffers:

| Buffer | Bytes | Where |
| --- | --- | --- |
| The canvas, 240 × 176 RGB565 (`APP_CANVAS_PX`: the sky in one band) | 84,480 | fm1-base `device/gfx.c` |
| The reverb's delay lines, 16,384 int16 | 32,768 | `app/app.c` `reverb_buf` |
| The looper's four patterns, 512 events each | 32,768 | `app/app.c` `loop_pool` |
| A pattern as saved, loaded or listed (and the settings) | 2,116 | `app/app.c` `pat_rec` |
| fm1-base's own | 4,696 | the platform |

In RAM, the sky (96 flakes, 24 far flakes, 24 effects, the drifts and the glaze) is about 7 KB and the engine
(16 voices, the percussion, the queue of 128 events, 48 scheduled) about 5 KB, the drone's chorus line and mono sum
5 KB, and its sine table 2 KB.

The sky draws at 30 frames a second (the header and the knobs only when they change).

### The keyboard (EDIT, GLO)

A key's note, part and MIDI channel are kept from its press, so its release matches whatever was turned since. A
latched part (LATCH) keeps its notes after the keys go up; the next press of that part, once all its keys are up,
ends them first, and pressing the one latched note again only ends it. Turning LATCH ends notes no longer latched;
SPLIT, BASS, the octave, the weather and PLAY's stop end every key's note (keys still held sound again at once). A
panic clears the keys' state with the engine's. Each voice carries its part (`ENG_KIND(kind, part)` in an event's
c, the top two bits), and the part's level (`P_LVL_SNOW`, `_LEAD`, `_BASS`) scales it as it sounds, so a level
turned moves notes already sounding. The five bass sounds are `VDEF` rows like the weathers'. The settings record
became FLR3 (28 bytes); an FLR1 or FLR2 record (20 bytes) is carried over with the new fields at their defaults.
`basic.txt` plays the split, the latch's three cases, LATCH off, the bass on the snow and the levels, and ends with
no voice, key or MIDI note left sounding.

Keys that "didn't sound" (the owner, on the FM-1): two causes, both fixed. (1) A voice taken for a new note was the
quietest one, and a note only just begun is quiet while it rises: with the snow keeping 14..16 voices busy, the next
landing took a key's voice before it was heard. `voice_take` now counts a rising or holding voice at full level, never
gives a held key's voice to a landing (a landing that finds only held keys is dropped), and keys still steal from
landings. `test_keys_kept` checks both. (2) The keys were read as a state at each frame or input pass, so a press and
release between two reads was lost; the sensed keys (F3..C5) are now read as touch_take's events, the top row and the
remote's keys as state (lib/touch.h), each released only by its own source. `basic.txt` ends with a 10 ms tap that
must sound. Soft presses are also louder than before (a key's gain is 0.35 + 0.65 x velocity, a landing's still
steeper). HOME's line gives the slowest frame since it was last asked: 10 ms on the FM-1, so a key waits at most
that long for its frame.

Landing lights (the owner asked for them): each landing lights the key of its pitch class for 140 ms at
`plat_lights_mid`'s level, so a held key (bright) stays distinct. The render pushes a mask of keys a block into a
16-entry ring (one writer, one reader), and `input()` takes it each pass. The note is folded by octaves into the
lead's keys (from the split up), or the bass's (below it) when the snow plays the bass sound; a bass range narrower
than an octave lights nothing for a pitch class it lacks. Chimes light nothing. `basic.txt` checks `key_lights`.

The top row (C#5..G5) glows faintly whatever Flurry lights: fm1-base's top-row velocity probe (`plat_sense`, which
lib/touch.c turns on) reads that row through PA10, the row's LED line, as an input with its pull-up while each column
is latched (bsp/boards/fm1/fm1_input.h, `fm1__an_start`), so a little current runs through those seven LEDs every
third scan frame. fm1-base has no call to keep the probe off and the rest of the sensing on, so GLO's VELOCITY at
FIXED (0, where velocity already counted for nothing) turns the sensing off (`touch_on(0)`, `keys_sensing()`): the
glow goes, and every key is read as plat_keys' state (its 9 ms release debounce keeps a short tap long enough for the
input pass). Switching ends every key's note, since the keys change source; `basic.txt` plays a key either way.
Worth raising with fm1-base: a probe-off option, or the LED line held low between probe reads.

### The scenes (ENV)

`app/scene.c`, included by `app.c`. Each time of day is a sky gradient (its horizon color gathering low down), the
light on the scenery (each channel scaled: every scenery color is given as by day), the far flakes' color, how many
stars show and how many windows of 8 are lit, and the moon or the sun (high and pale by day, low and warm at dawn on
the left and dusk on the right). The snow, the falling weather and lit windows keep their own colors. The settings:
FOREST (two rows of pines), CABIN (pines, the cabin and its smoke), TOWN (houses with pitched roofs, a church, street
lamps, smoke from two chimneys), CITY (pale far towers, the street's buildings with rows of windows, a few going on
and off, an antenna's blinking light) and TROPICAL (the sea with the moon's or the sun's path on it, a beach, palms
whose fronds the wind blows). Roofs carry the snow of the drifts beside them. The layout is made again only when the
scene changes.

The time (D21) is a phase, 0..4 (NIGHT 0, DAWN 1, DAY 2, DUSK 3, round again), not one of the four: `tod_mix` mixes
the two times either side of it (the sky's two colors, the light on the scenery, the far flakes, the stars' share and
the windows lit, which go on and off one by one as it moves), and the colors are mixed again each time the phase
moves 1/128 of a quarter. The sun moves along an arc by it, from below the ground on the left a little before DAWN to
high by DAY (pale, smaller) and down on the right a little after DUSK (large, warm, a glow), setting behind the
scenery and then the ground; the moon rises over on the right before NIGHT, is highest at NIGHT, and sets after.
TIME on NIGHT, DAWN, DAY or DUSK glides there, two seconds a quarter, the shorter way round (`scene_time`; a set
loaded too). On AUTO the phase runs on while the snow falls at k (0.3 + 0.7 d), d the way from the nearest dawn or
dusk (0..1): three times as slow there as through the night and the day, a quarter taking ln(1/0.3)/(0.7 k), k set so
a day is 960 s; nearly half the time (48%) is spent within a third of a quarter of dawn or dusk. `tests/time.txt` takes a
picture each minute of a day (DAY at 8 minutes, round again at 16), checks it stands still while stopped, and checks
the glides. The settings record became FLR2 for the two bytes; an FLR1 record is carried over with CABIN at NIGHT.

### The render's load

HOME on the sky page says the load: the CPU's share of the audio interrupt's time and the dropouts since power-on
(the header), then each part of the engine (the screen reader only: `fm1_remote.py listen tap HOME`). The engine
times its parts with the clock the app gives it (`eng_set_clock(plat_ticks24)`); the host tests set none.

Measured on the FM-1, 2026-12-22, in percent of a block's time (256 frames, 5.8 ms):

| Settings | Voices | Bells | Reverb | Air | The rest | Engine |
| --- | --- | --- | --- | --- | --- | --- |
| FLURRY, the defaults, first build | 54 | 0 | 8 | 4 | 3 | 68 |
| The same, bells full on SHAKE, first build | 48 | 23 | 8 | 4 | 3 | 85 |
| FLURRY, the defaults | 24 | 0 | 8 | 4 | 3 | 38 |
| The same, bells full on SHAKE | 17 | 9 | 8 | 4 | 3 | 40 |
| POWDER, everything full, 84 BPM | 25 | 10 | 8 | 4 | 3 | 48 |
| FREEZING RAIN, everything full, 84 BPM | 27 | 10 | 8 | 4 | 3 | 51 |
| POWDER, everything full, 180 BPM | 23 | 13 | 8 | 4 | 3 | 51 |

No dropouts in any of them. The first build's sines were fastmath's polynomial (degree 13), three a voice a sample,
and each sample went through a switch on the envelope's stage; the bells kept their resonators in memory and
tested for a strike every sample. Now the voices run on 32-bit phases through a 512-point sine table, linearly
interpolated (error 2e-5, -94 dB), in runs of one envelope stage (`env = env * em + ea`), compiled without the
noise or the detune where the voice has none; the bells run between strikes with their state in registers, and a
jingle stops at -43 dB instead of -52. The pool of 16 voices and 16 jingles bounds the load: more notes steal, they
do not add.

The bells that "glitched" on the first install were an earlier design (noise bursts), rewritten as resonators
before the load was measured. The second install, with the resonators, read 83% (smoothed over 16 blocks) and one
dropout since power-on with the bells full: close enough to the edge that a burst (a shake starts up to seven
jingles at once) may have dropped audio. Not proven; the load now leaves room either way. Recorded from the FM-1's
USB audio, bells full on SHAKE: no gaps, no repeated blocks, and no edge sharper than in the host simulator's render
of the same settings.
