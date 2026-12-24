# FLURRY

Flurry is a generative music box for the M-VAVE FM-1. Weather falls across a night sky, and each flake or drop that
lands plays a note. Notes always land on the beat, and where a flake lands sets its pitch: low notes on the left,
high on the right. The wind pushes the flakes sideways, so it changes the tune but never the rhythm. Snow piles up in
drifts and softens the sound, rain melts it, and freezing rain glazes the ground with ice.

![FLURRY snowing: big six-armed flakes over a row of pines and a lit cabin, the moon, drifts on the ground, and the four knobs along the bottom](img/screen-playing.png "FLURRY snowing")

▶ **Watch the demo:** [Flurry on YouTube](https://youtu.be/042SNccFRSY)

---

## Contents

1. Install
2. The screen
3. Controls
4. The weather
5. Scales and chords
6. Percussion
7. Saving
8. MIDI
9. Troubleshooting

---

## 1. Install

To install it from the browser, use Chrome or Edge. Connect the FM-1 by USB, open the installer and press Install.
The browser asks once to allow MIDI, so allow it. Don't unplug the cable while it writes.

To install it from a terminal, run `python3 tools/fm1_install.py flurry-VERSION.fwsc`.

Installing replaces the firmware on the FM-1. If that firmware can back up what it saved, back it up first. To go
back to the stock firmware, use the installer's last section.

---

## 2. The screen

When the FM-1 starts, FLURRY appears over a night sky. Snow falls and a soft breeze blows swirls of wind across it, and after about three seconds it fades into the screen below. Press any key, button or knob to skip it.

- **The top line** shows the weather, the root and scale, the tempo, and a play mark (a square when stopped). With a
  chord progression on, the chord playing now (I to VII) is shown beside the tempo. With the looper on, its pattern,
  state and place (P1 LOOP 2.3/4) are shown there too, with a line under the top line that fills beat by beat. While
  the looper waits, counts in, records or overdubs, the whole top line turns red and flashes on every beat (see the
  looper, below). When you turn or press something, it shows what changed for a moment.
- **The sky** is the middle of the screen. Weather falls, lands and builds up on the ground.
- **The scene.** Press ENV: K1 SETTING picks FOREST, CABIN, TOWN, CITY or TROPICAL, and K2 TIME picks NIGHT, DAWN,
  DAY, DUSK or AUTO. On AUTO (the default) the day goes round while the snow falls: night, sunrise, day, sunset and
  night again, about 16 minutes for a whole day, slowing down through sunrise and sunset. It stands still while the
  snowfall is stopped. Picking NIGHT, DAWN, DAY or DUSK holds that time, and the sky glides there over a few seconds.
  The sun rises on the left, is high and pale by day, and sets on the right; the moon is up through the night. Windows
  and street lamps come on one by one toward dusk and go out after dawn. Snow settles on the roofs, and smoke from the chimneys
  leans with the wind. The scene itself is only a picture.
- **The drone.** On the same page, K3 DRONE picks a long held note under the snowfall, from shimmery high to
  mysterious low: SHIMMER, HALO, HOLLOW, DEEP or ABYSS. K4 LEVEL turns it up from OFF. It holds steady, with a gentle
  chorus on its upper notes for width. With a chord progression on, it follows each chord's root; with CHORDS OFF
  or RANDOM, every 4 or 8 bars (at random) it moves to one of the notes the snow played since its last move. Each
  new note swells in over a couple of seconds while the last one fades away. It starts on the key's root when you
  press PLAY. It goes quiet
  when the snowfall stops, and SELECT's filter shapes it like the other instruments.
- **The bottom line** names the four knobs K1 to K4 and shows their values. The panel has no labels for them, so
  this is where to look.

---

## 3. Controls

| Control | What it does |
| --- | --- |
| PRESET | The weather (section 4) |
| SELECT | A live filter on the instruments (the notes, the keys and the percussion; not the wind). Left of center it closes a low-pass, right of center it opens a high-pass, and in the middle it is OPEN. It is not saved: the FM-1 starts with it open |
| ALGO | A gust by hand. Turn it clockwise and the wind rises at once, whatever WIND is set to; a full turn is a loud gust. It holds while you keep turning, then dies away over about two seconds. The flakes blow with it, and the chimes ring |
| SEL | The key and chords page (section 5): root, scale, chords; press it again for the scale lock, a third time (or HOME) to go back |
| ENV | The scene page (section 2): where the weather falls, the time of day, and the drone. Press it again, or HOME, to go back |
| K1 TEMPO | The speed, 40 to 180 BPM. Flakes fall faster too, and still land on the beat |
| K2 AMOUNT | How much falls |
| K3 WIND | CALM, BREEZE, GUSTY, GALE or BLIZZARD. The knob rests on each name as you turn it; keep turning after a pause to go on. Between names the screen shows + or − |
| K4 SPACE | The reverb |
| FX | The percussion page (section 6), and back. HOME also goes back |
| HOME | On the sky's page: how hard the sound engine works (CPU %, and XRUNS: audio dropouts since power-on) |
| Keys | Play along in the weather's voice, or split into bass and lead (EDIT). A key you hold lights brightly; each flake that lands lights the key of its note softly for a moment (above the split, or below it when the snow plays the bass) |
| EDIT | The keyboard page: split, latch, the bass sound, and whether the snow plays the lead or the bass. Press it again for the lead's sound, and a third time to go back (section 3) |
| GLO | The levels page: the lead, the bass and the snow, and how much the keys' velocity counts (section 3) |
| LFO | Shaping the sound: attack, decay, tone, and an LFO that moves the pitch, volume, brightness or pan in time with the tempo. Press it again for the LFO's page, a third time (or HOME) to go back (section 3) |
| OCT− / OCT+ | The keys' octave |
| PLAY | Start or stop the snowfall. Stopped, nothing falls and every note fades out, but the snow on the ground stays |
| REC | The looper: record what you play on the keys, and it plays back in a loop over the snow (below) |
| SEQ | The looper's two pages: pattern, length, quantizing and level; metronome, count-in and clearing. Press it again for the second page, a third time (or HOME) to go back |
| SAVE | The save screen: keep your settings, or the looper's four patterns as a set (lit when a setting has changed) |
| MASTER | The volume |

### Playing along

Press **EDIT** for the keyboard page:

| Knob | What it does |
| --- | --- |
| K1 SPLIT | OFF: every key plays the lead (the weather's voice). Or a split point from A3 to C5: the keys below it play the bass, an octave lower, and the keys from it up play the lead |
| K2 LATCH | OFF, BASS, LEAD or BOTH: a latched part keeps sounding after you let go. Play that part again to replace what it holds, or press the one held note again to stop it |
| K3 BASS | The bass sound: SUB, WARM, PLUCK, FM or BOWED |
| K4 SNOW | LEAD: the snowfall plays the weather's voice. BASS: it plays the bass sound, two octaves down |

Press **EDIT** again for the lead's sound (EDIT stays lit, and the bottom right corner shows 1/2 or 2/2 for the page you're on; press it once more, or HOME, to go back):

| Knob | What it does |
| --- | --- |
| K1 LEAD | WEATHER: the keys play the weather's voice. CRUNCH: each key is a footstep crunching in snow, the same sound as the STEPS percussion, a heel then a toe, tinted with the key's note; it keeps crunching softly while you hold it. Footsteps stay dry: SPACE's reverb leaves them out |

Press **GLO** for the levels page:

| Knob | What it does |
| --- | --- |
| K1 LEAD | The lead keys' level |
| K2 BASS | The bass keys' level |
| K3 SNOW | The snowfall's level: the landings and the wind chimes |
| K4 VELOCITY | How much the force you play with counts. 100%: fully. FIXED (all the way down): every note at one level, and the keys' touch sensing is switched off. That also stops the faint glow on the top seven keys (C#5 to G5), which the sensing causes |

A level of 80% is the normal level, and 100% is a little louder. Stopping the snowfall ends latched notes too.

### Shaping the sound (LFO)

Press **LFO** to shape how the notes sound, and LFO again for an LFO that moves them in time with the tempo. Both
pages start at NORMAL and OFF, so nothing changes until you turn something.

| Knob (first page, SHAPE) | What it does |
| --- | --- |
| K1 ATTACK | OFF (each sound as it is), or a slower start, up to 2 seconds: a note swells in instead of striking. A slow swell also leaves out the strike's click |
| K2 DECAY | How long the notes ring, and how long they fade when you let go: from 0.25X (short, dry) through NORMAL to 4.00X (long) |
| K3 TONE | Darker or brighter: from 0.25X (dark, nearly pure) through NORMAL to 4.00X (bright, glassy). The plucked and bowed sounds open or close their filter instead |
| K4 APPLY | Which notes the shaping and the LFO change: ALL, SNOW (the landings), KEYS (the lead and the bass), LEAD or BASS. The looper's notes count as the keys they were played on |

ATTACK, DECAY and TONE change the notes that start after you turn them; notes already sounding keep their shape.

| Knob (second page, LFO) | What it does |
| --- | --- |
| K1 RATE | How fast, in time with the tempo: one cycle every 1/16, 1/8, 1/4 or 1/2 note, or every 1, 2 or 4 bars. Each cycle starts on the beat |
| K2 DEPTH | How much, from OFF to 100% |
| K3 TARGET | What it moves: PITCH (vibrato, up to half a semitone each way), VOLUME (tremolo, down to silence at 100%), BRIGHT (brighter and darker, up to an octave and a half each way) or PAN (from side to side) |
| K4 WAVE | Its shape: SINE, TRIANGLE, SQUARE (softened, so it doesn't click) or RANDOM (gliding from one random value to the next each cycle) |

The LFO moves the notes that are already sounding. A fast RATE on PITCH is a vibrato; a slow one (2 or 4 bars) is
a gentle warble, like an old tape. The chimes, the crunch lead and the drone are left as they are.

### The looper

Record a few bars on the keys and Flurry plays them back in a loop, in time, while the snow goes on falling.

1. Press **REC**. It blinks, the top line turns red and shows READY, and the metronome starts ticking. (If the
   snowfall was stopped, it starts.)
2. Play. Recording starts with your first note, on the beat nearest to it. The top line shows REC and where you
   are, big, as bar.beat out of the length (REC 2.3 /4: bar 2, beat 3, of 4 bars), how many bars are left (LAST
   BAR in the last one), and a bar along its bottom that fills beat by beat. It flashes on every beat, brighter on
   the first beat of each bar, and so do the keys' lights. REC blinks off on every beat too, longer on each bar.
3. After LENGTH bars it loops by itself, and the top line shows LOOP and where the loop is; REC flashes each time
   it comes round to the start. To end it sooner, press REC while you're recording: it ends at the end of that bar, and
   the loop is as many bars as you played. Pressing up to a beat after a bar line still ends it at that bar line,
   so you can press on the next downbeat.
4. Press **REC** while it loops to play more on top (DUB). Press it again to stop adding.

**Count-in.** With COUNT-IN set (the second SEQ page), REC doesn't wait for your first note: the metronome counts
that many beats, starting on the next beat, and the take starts right after them. The top line shows COUNT and the
beats to go. A note you play in the last half beat of the count goes in at the very start. Press REC during the
count to cancel it.

**The metronome** ticks on every beat while the looper waits, counts in, records or overdubs, higher and louder on
the first beat of each bar. It's silent while the loop just plays. Set its volume, or OFF, on the second SEQ page.
It isn't sent over MIDI, and the reverb and filter leave it alone.

To leave empty space, just don't play: the silent beats are recorded as time. A rest at the end of the loop is the
same as a rest before your first note when it comes round again, so starting on your first note loses nothing.

A note you're still holding when a take ends goes into the loop as long as you hold it, even across the loop's end. The loop
plays in the sounds you recorded it in, and follows TEMPO. PLAY stops it with the snowfall; press PLAY again and it
starts from its beginning. The patterns stay until the FM-1 is switched off; to keep them, save them as a set
(Saving, below).

**Patterns.** The looper has four patterns, each its own loop with its own length. K1 PATTERN on the first SEQ page
picks one. While a loop is playing, the one you pick is queued: the footer and the top line show it (1 > 3, P1>3),
and it starts when the loop playing now comes round to its end, so the change lands on time. Turn back to the one
playing to cancel. An empty pattern you switch to is silent: press REC to record into it. While the loop is stopped,
the pattern changes at once.

Press **SEQ** for the looper's first page, and SEQ again for the second (1/2 and 2/2 at the bottom right):

| Knob | What it does |
| --- | --- |
| K1 PATTERN | Which of the four patterns plays (queued while a loop plays, as above). EMPTY marks an empty one |
| K2 LENGTH | How long a new recording runs: 1, 2, 4 or 8 bars, or AUTO: it runs until you press REC (up to 32 bars), and the top line counts the bars without a total. A loop you've already recorded keeps its length |
| K3 QUANTIZE | OFF, 1/16 or 1/8: moves each note you record to the nearest sixteenth or eighth, keeping its length |
| K4 LEVEL | The loop's volume, from 100% (as you played it) down to MUTE |

| Knob (second page) | What it does |
| --- | --- |
| K1 METRO | The metronome's volume, 5% to 100%, or OFF |
| K2 COUNT-IN | OFF (recording starts with your first note), or 2, 4 or 8 beats counted before the take |
| K3 CLEAR | Turn it either way to erase the pattern playing. It shows how many notes it holds |

A pattern holds up to 256 notes. When it's full, the screen says LOOP FULL and the notes you play after that aren't
recorded.

---

## 4. The weather

| PRESET | What falls | What you hear |
| --- | --- | --- |
| POWDER | Fine powder, drifting | Soft, high celesta pings |
| FLURRY | Big flakes, sparse | Music-box tines |
| WET SNOW | Heavy clumps | Low, soft mallets |
| GRAUPEL | Small pellets that bounce | Glassy plinks, one per bounce, fading |
| SLEET | Slanting streaks and pellets | Noisy ticks with the notes |
| HAIL | Hard white balls, bouncing high | Glass and wood, louder |
| FREEZING RAIN | Streaks that freeze where they land | Short harp plucks on the eighths, bright then mellow, with an icy shimmer |
| RAIN | Streaks and ripples | Short plucks, and a hiss |
| ICE FOG | A slow haze of tiny pellets | Soft bowed strings that swell in and linger |
| BLIZZARD | A dense, driven sky | Violin, mostly quiet, with an accent now and then |
| SNOW SQUALL | Thick, gusting bursts | Pizzicato strings, mostly soft |
| DIAMOND DUST | A few glints hanging in clear air | A hollow pulse synth |

![GRAUPEL: small pellets bouncing on the snow](img/screen-graupel.png "GRAUPEL")

The first eight weathers are struck or plucked: tines, mallets, glass, and FREEZING RAIN's iced harp. The last four
are synth and string sounds. The dense skies (BLIZZARD and SNOW SQUALL) play many notes, but most of them softly, and at most ten
of their notes sound at once, so they stay a bed under the keys. The far, small flakes behind make no sound at all.

Snow builds up in drifts, and the deeper it gets, the softer everything sounds. Rain melts the drifts. Freezing rain
leaves a glaze of ice on the ground.

![FREEZING RAIN: pale streaks falling, and ice glinting on the ground](img/screen-freezing-rain.png "FREEZING RAIN")

The wind does more than push the flakes. The wind is heard as well. It blows in gusts that build, sweep from left to right and die away,
with quiet lulls between them, brighter and louder the harder they blow. You can see the gusts too: pale,
see-through swirls of wind blow across the sky, more of them the harder it gusts, and none in a calm. A strong wind can whistle in the key, and it
pushes notes a little off pitch. The rain's hiss rises and falls slowly on its own. Both stay under the notes. Watch the cabin's chimney: its smoke rises straight up in a calm and lies almost flat
in a blizzard. Snow settles on its roof as the drifts grow, and rain washes it off.

---

## 5. Scales and chords

SEL's page (below) picks the scale. The first six are the usual ones: MAJOR PENTA, MINOR PENTA, MAJOR, DORIAN, LYDIAN and MINOR.
The other six are carol scales, each made of the notes its carol's melody uses: JINGLE BELLS, SILENT NIGHT,
O CHRISTMAS TREE, HURON CAROL, CAROL OF THE BELLS and UP ON THE HOUSETOP. The root applies to all of them.

Press **SEL** to open the key and chords page. SEL lights up while it is open, and 1/2 at the bottom right shows
there's a second page:

| Knob | What it does |
| --- | --- |
| K1 ROOT | The root note, C to B |
| K2 SCALE | The scale. The full name is shown at the top |
| K3 CHORDS | OFF: single notes from the whole scale. RANDOM (the default): notes from the whole scale, half of them single notes and half chords, so melody and harmony mix. Otherwise every flake and key plays a chord, and the snowfall follows a chord progression: 1-4, 1-5-6-4, 1-6-4-5, 1-4-6-5, 6-4-1-5, 1-6-2-5 or 1-3-4-5 |
| K4 EVERY | How long each chord lasts with a progression: 1, 2, 4 or 8 bars |

Press **SEL** again for the second page (2/2):

| Knob | What it does |
| --- | --- |
| K1 LOCK | The scale lock: keeps the keys on SEL's root and scale. OFF: each key plays its own note. WHITE: the white keys play the scale in order, the lowest one the root (C3 to B3) and each next white key the next note up; the black keys are silent. FULL: every key plays the scale's note nearest its own, so nothing is out of the scale (in a five-note scale some neighboring keys play the same note; halfway between two, the lower) |

**RANDOM** treats the flakes and the lead keys the same way: each note is either played alone or becomes a chord, at
random, about half and half. A chord is one of the key's chords that has that note in it, built up from the note,
and some are just two notes. There's no progression, so no chord name at the top and no root in the bass.

With a progression on, everything plays chords:

- **Each flake** that lands plays the chord playing now, built up from its note, so low flakes on the left give low
  chords and high ones on the right high chords. A graupel or hail bounce plays just its note.
- **Each key** (the lead's, above the split) plays a chord on its own note, the three notes of the key that stack on
  it: in C major, C gives C E G, D gives D F A, E gives E G B. Hold a few and they all sound; let one go and only its
  chord ends. The bass keys and CRUNCH stay single notes.
- **The wind chimes** ring single notes of the chord, and as each chord begins, its root sounds softly in the bass (in
  EDIT's BASS sound, at GLO's BASS level).

The numbers are the chords' places in the scale, so the same progression works in any scale. In a minor scale, 3, 6
and 7 are its own flat third, sixth and seventh. In a scale of five or six notes, the chords come from the full major
or minor scale it belongs to, so a chord can bring in a note the scale leaves out: in C MAJOR PENTA, chord 4 is
F A C. With CHORDS OFF, every flake and key plays a single note. The progression starts again from its first chord whenever you press PLAY.

![The key and chords page: the root, the scale, the progression 1-5-6-4 and two bars a chord, with chord V shown at the top](img/screen-chords.png "The key and chords page")

---

## 6. Percussion

Press FX for the percussion page. The four knobs then set:

| Knob | What it does |
| --- | --- |
| K1 BELLS | Sleigh bells. Turn it up from OFF |
| K2 RHYTHM | How the bells play: QUARTERS, EIGHTHS, GALLOP or SHAKE |
| K3 STEPS | Footsteps crunching through snow, a step every half note. Turn it up from OFF |
| K4 CHIMES | Wind chimes, in the key. They ring more often when the wind gusts. Turn it up from OFF |

![The percussion page: BELLS, RHYTHM, STEPS and CHIMES along the bottom](img/screen-percussion.png "The percussion page")

The percussion plays only while the snowfall does. Press FX again, or HOME, to go back to the sky's knobs.

---

## 7. Saving

Press **SAVE** for the save screen. Its top row is SETTINGS (CHANGED if something has changed since you last saved
them), and under it are eight sets, SET 1 to SET 8. Each set has a name (UNNAMED until you give it one) and holds
the looper's four patterns and all your settings as they were when you saved it. The patterns are shown as four boxes
with each pattern's length in bars (an empty box is an empty pattern). A small mark shows the set you last saved or
loaded.

- **PRESET or K1** picks a row. The screen opens on SETTINGS, or, when the looper holds something, on the set you
  last used (or the first empty one).
- **SAVE** keeps the row picked: the settings, or all four patterns in that set. Saving to an empty set opens the
  name screen first (below), with a random name to keep or change. Saving over a set that holds something asks first:
  press SAVE again to replace it; it keeps its name. A note still held while you overdub isn't saved.
- **EDIT** on a set that holds something opens the name screen to rename it.
- **K2 LOAD** loads the set picked into the looper's four patterns, and pattern 1 starts playing from its beginning.
  It also brings back every setting saved with it: the weather, tempo, root and scale, the scene, the keyboard, the
  levels, the looper's and the LFO pages, everything on the SETTINGS row. If the looper holds something, the first
  turn asks and a second turn loads it. A set saved before sets kept settings loads its notes alone (NOTES LOADED).
- **K3 DELETE** empties the set picked: a turn asks, a second turn deletes.
- **HOME**, or any page button, goes back.

**Naming a set.** The name screen shows the name in big letters, up to 12 characters, with a line under the cursor.
You type on the keys, as on an old phone:

- **The white keys** type letters in pairs, from the lowest key: AB, CD, EF, GH, IJ, KL, MN, OP, QR, ST, UV, WX, YZ,
  then 1234, 5678 and 90-. Tap a key once for its first letter; tap it again quickly to change it to the next one.
- **The black keys** edit: F# moves the cursor left, A# moves it right, G# types a space, C# deletes the character
  before the cursor, and D# switches the white keys to numbers and signs (1 2 3 4 5 6 7 8 9 0 - . ' & ! ?, one a key)
  and back.
- **PRESET or K1** moves the cursor, **K2** changes the character at the cursor (at the end, it adds one), and **K3**
  picks a random name.
- **SAVE** keeps the name (and saves the set), and **HOME** goes back without saving. The keys don't play notes
  while you name.

You can't save or load while a take is being recorded (STOP RECORDING FIRST); finish it, or wait for it to loop.
Loading a set doesn't change the settings the FM-1 starts with: SAVE lights to show they've changed, and saving the
SETTINGS row makes them the ones it starts with. Saving or
deleting a set can break up the sound for a moment while it writes to the flash.

The settings are the weather, root, scale, the knobs on every page and the keys' octave. SAVE is lit while the save
screen is open, and when a setting has changed since you last saved. Flurry starts snowing as soon as it is switched
on, with the settings you saved. The sets can be backed up to a computer with the companion (set1-pattern1 and on).

---

## 8. MIDI

Flurry is a USB-MIDI device:

- **Channel 1:** every landing and wind chime, each note ending about 120 ms later.
- **Channel 2:** the keys (the lead keys, when the keyboard is split).
- **Channel 3:** the bass keys, when split.
- **Channel 4:** the looper's notes.

Plug it into a computer and the snowfall can play any synth.

---

## 9. Troubleshooting

- **No sound.** Check MASTER, and that the top line shows the play mark. If it shows a square, press PLAY. At a low
  AMOUNT, notes can be a few seconds apart.
- **Everything sounds dull.** Deep snow muffles the sound. Let some rain fall to melt it.
- **The FM-1 won't start.** See felucca-bsp's `tools/fm1_rescue.sh`.

M-VAVE and FM-1 are trademarks of their owners. Flurry is not affiliated with M-VAVE.
