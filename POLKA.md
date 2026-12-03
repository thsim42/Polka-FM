# Polka-FM controls (v0.5)

Polka-FM turns the FM-1 into a four-piece polka band: **tuba, baritone horn, accordion (or trombone) and clarinet**,
with a singer on the keys and a beer tent that claps along. No menus, no pages. Turn it on, pick a meter, press PLAY.

## The start screen

At power-on, and again after every song, the FM-1 shows an alpine picture: a chalet, a cow, a couple in
Lederhosen and Dirndl under a purple sunset. The village lives while nothing plays: the couple strolls to and fro,
the cow wanders about (with the meter on its side), smoke puffs from the chimney and now and then a cloud drifts by
behind the mountains. The settings are kept from song to song.

| Control | What it does |
| --- | --- |
| **OCT− / OCT+** | The meter: **4/4** (the polka), **3/4** (waltz, Ländler), **6/8**. It is shown somewhere in the picture. Find it! |
| **ALGORITHM** | A save slot, 1 to 5: the chalet's five windows. Lit = saved, the selected one twinkles. A saved slot loads as you select it. At power-on slot 1 loads if it is saved. |
| **SAVE** | Saves meter, tempo, levels, volumes, reverb, key and harmony mode into the selected slot. A full slot needs SAVE **held** (1 s). Kept after power-off. |
| **PLAY** | A 4-bar intro (five of them, taking turns), then the band (and the playing screen) |
| **OP6, PIT, GLO, MONO, POLY** (black keys) | Pick the intro for the next PLAY: OP6 the vamp, PIT the stop hits, GLO the squeezebox, MONO the tuba walk, POLY the fanfare. The key glows softly; another one takes over, the same one again goes back to the intros in turn. Only before PLAY: while the band plays they are the singer's keys again. (The rightmost black key is kept free.) |
| **HOME** held 3 s | Everything back to the start: tempo 120, levels, volumes, reverb 3, 4/4, B♭. The cow says "MUH!". The save slots are kept. |
| **HOME + SAVE** held 3 s | The same, and all five save slots are emptied too |
| **EDIT** | The harmony mode (below): a big beer glass with the mode's name shows over the picture while EDIT is held and for 2 s after; each press the next one |
| Knobs, MASTER, GLO, ARP, LFO | As below; the sky shows what they set |
| **The keys** | The singer (below), to try her out before the song (not the five intro keys, nor the low F and F#) |

## Playing

```
 MASTER   SELECT          KNOB 1    KNOB 2     KNOB 3       KNOB 4
 volume   tempo           tuba      baritone   accordion /  clarinet
                                               trombone
 PRESETS  ALGORITHM       OCT-  OCT+                        SEL  GLO
 reverb   chord           breaks                            key  volume

 Buttons:  ARP speaker mode   EDIT harmony mode   LFO claps / "Hey!"   FX yodel   HOME pleasure mode
 The keys: the singer
```

| Control | What it does |
| --- | --- |
| **MASTER** (top left) | Volume of the whole band, or of the instrument GLO picked (v0.5: the top of the knob is the old 60 %, about 9 dB quieter, the same curve) |
| **GLO** | Picks what MASTER sets: ALL → tuba → baritone → accordion → clarinet → ALL. Held, or 4 s without touching MASTER: back to ALL. A thin line under the instrument's notes shows its volume. |
| **SELECT** (top right) | Tempo, 80 to 140 BPM (starts at 120). In 6/8 the band plays a third faster, so a dotted quarter at 124 is 110. |
| **PRESETS** (bottom left) | Reverb, 0 to 10: 0 dry, 1 a room, 2–6 a hall growing to a big hall (3, the start, is about v0.21's sound), 7–10 the big hall with echo, 10 "over the top of the mountain". The mountain in the lower left grows with it. |
| **ARP** | **Speaker mode** on/off, for the FM-1's built-in speaker: the tuba and baritone louder against the others, the middle of the sound lifted, the bass heard through its harmonics (the speaker EQ's BASS+) and a gentle compression. Turn it off for headphones. ARP lights while it is on and a small cowbell shows on the top line; it is kept after power-off. (The FM-1 cannot tell when headphones are plugged in, so it is a switch. v0.31 had it on FX.) |
| **The keys** | The **singer** (all but the low F and F♯): she sings the key you press on "aah", a little louder the higher the note and when she goes up, a little softer low and going down. Tap for a clean note; hold about half a second and a vibrato fades in; hold 1.5 s and she **yodels**: a hard flip up to the octave and back, ten flips a second at any tempo, "aah" below and a bright "ee/eh" on top, like a yell. While she sings, the keys light up with her notes and the clarinet and trombone play a little softer. She has one of the eight voices of her own; the band has the other seven. |
| **FX** held | Every note yodels at once |
| **LFO** | The beer tent **claps** along on the backbeat (4/4: 2 and 4; 3/4: 2 and 3; 6/8: 1 and 4), on/off. LFO lights while they clap; after 16 bars without claps it breathes as a reminder. |
| **LFO** held 0.6 s | The crowd shouts **"Hey!"** on the next Hey beat (4/4 and 6/8: beat 4, 3/4: beat 1). The clarinet and accordion/trombone drop out for that beat; the tuba and baritone keep going. |
| **EDIT** | The **harmony mode**, round through five, shown as a beer glass in the lower right corner (kept in the save slots). Click through them: the glass blinks the one picked, and 1.5 s after the last press it is taken; the band leads into it over the last two beats of a bar and it sounds from the bar line: **full mug with foam** the home key (major; over the IV the tunes stay in the key's scale, its flat 7th only as a quick passing note), **full mug, no foam** follow the chord (v0.31's sound), **empty glass upright** relative natural minor (G minor in B♭: i, iv, v), **on its side** relative melodic minor (i, iv, V7), **upside down** relative harmonic minor (i, iv, V7). In minor the chord knob gives i in the middle, iv to the right and V7 (or v) to the left, low and high as before. |
| **HOME** | **Pleasure mode** on/off: the whole screen becomes a dancing pixel scene in time with the music, the next one each time, round through all nine (Schuhplattler, the arm-hook spin, couples dancing the polka, the Stammtisch, the lads under the table with a girl dancing on top, a cow conga, the tuba player's flying hat, a yodeler on his peak, a waitress with ten mugs). Every control keeps working. Press again for business mode. |
| **ALGORITHM** (bottom right) | The chord, five places: **low IV, low V7, I (root), high IV, high V7**. Turning right also moves the tuba and baritone higher and the accordion (or trombone) lower. |
| **Low F held** + ALGORITHM | **Hidden chords**: while the keyboard's lowest F is held, two more places show next to the I: **ii** to its right and **vi** to its left (in B♭: Cm, Gm). In minor: **III** and **VI** (in G minor: B♭, E♭). |
| **Low F♯ held** + ALGORITHM | The same with **II7** to the right of the I and **VI7** to its left (in B♭: C7, G7). In minor: **II7** and **VII7** (in G minor: A7, F7). |
| | Let go of the key and the hidden places go away. If one of them is playing, the band keeps playing it, and a thin line marks its place between the chords, with a little note above it (F♯'s chords) or below it (F's). A turn of the knob goes to the next place showing (from the right one: the I or the high IV; from the left one: the I or the low V7) and the line goes. The low F and F♯ make no sound and glow softly while the band plays. |
| **OCT+** | A 2-bar **break** from the next bar line, going **up to the IV** (B♭ → E♭: the trio) |
| **OCT−** | A bigger 2-bar break going **down to the V** (E♭ → B♭: back home), slowing down a little |
| **OCT+ / OCT−** held 0.6 s | The same break without a key change |
| **SEL** (next to FX) | A quiet key change: the chord sounding becomes the new key, from the next bar line. It breathes while that is possible (the chord knob off the root). |
| **KNOB 1, 2, 4** | Tuba, baritone, clarinet: off, then complexity 1 to 5 |
| **KNOB 3** | Off, **accordion** 1 to 3, **trombone** 4 to 6, then round to off again. The picture switches between them. |
| **PLAY**, playing | A 4-bar outro from the next bar line (after a break: when it is over) |
| **PLAY**, held 0.6 s | Stop at once |
| **OCT− + OCT+** held 5 s | Update mode |

After a break or SEL the new key stays: the tunes, the chord knob (its root is the new key's I) and the screen
follow it. Any of the twelve keys can come up this way.

## The intro and the breaks

- **Intro** (4 bars, softer at first), five of them taking turns, one each PLAY (or the one picked on a black key
  before PLAY); all end with everyone on the V7 and the clarinet's pickup run into bar 1:
  1. the vamp: tuba and baritone oom-pah on I and V7, the accordion joins and swells on the I;
  2. the stop hits: the whole band, BUM . BUM, on I, IV, I;
  3. the squeezebox: the accordion alone on I and IV, the brass's oom-pah joins on the V7 (with the trombone on
     knob 3, or the accordion off: the vamp instead);
  4. the tuba walk (v0.5): the tuba alone in walking eighths on I and V7, then the baritone's oom-pah and the
     accordion's off-beat chords join it on the IV;
  5. the fanfare (v0.5): the clarinet (or the baritone, an octave down, when the clarinet is off) plays a tune up the
     chord, a leap and down again over the band's held chords on I, IV, I, the tuba on every "oom".
- **Prost!** At the start of every break two beer mugs clink on the screen with "PROST!", and the crowd says it.
- **Outro**: the last bar slows down by about a third, then the final chord is held (a fermata) and fades with the
  reverb.
- **Break** (2 bars): bar 1 is a unison stop hit, then a quick fill by the clarinet (or the accordion, or the
  baritone, whoever is playing) while the tuba walks on; bar 2 is the new key's V7, held, with the tuba walking up
  and a pickup, landing on the new I. The bigger break (OCT−) holds its first chord, plays the fill in eighths and
  slows down by up to 16 % over its two bars, back to tempo on the landing.

## Meters

The band counts in eighth-note beats of two steps each: **4/4** is the polka of v0.2 (8 steps a bar, "oom" on 1 and 3,
"pah" on 2 and 4), **3/4** has 6 steps ("oom" on 1, "pah-pah" on 2 and 3, the tuba's fifth every other bar), **6/8**
has 12 ("oom" on 1 and 4, "pa-pa" between). Every instrument and level has its own pattern in each meter; the tunes
are fitted to it (3/4 keeps a tune bar's beats 1, 3 and 4; 6/8 swings it, each eighth pair a quarter and an eighth).

## When a chord change lands

Changes land on the **next bar line**. The knob counts as released once it rests for 0.15 s. Until then the whole
band stays on the chord that is sounding; the lead-in points at the new one, a little accented (in 4/4; the other
meters use their bar's last two beats and last beat the same way):

- Released **before beat 3**: beats 3 and 4 lead in. The tuba walks to the new root (B♭→E♭: B♭, C, D, then E♭).
  The clarinet, the accordion and the 2nd voices run into the new chord's third: down or up the scale, the last step
  chromatic (B♭, A, A♭ into G over E♭; F, G, G♯ into A over F7), and land on it at the bar line. The baritone leans on
  the chord tone next to the new third and lands on the third; held accordion chords lean towards it too.
- Released **before beat 4**: the same on beat 4 only (the tuba by a semitone into the new root).
- Released **during beat 4**: the change just lands on the next bar.

## The key and the tunes

The tunes stay in the key (B♭ major at the start): chord tones on the strong beats, passing notes between, mostly
steps and small leaps, and every 4-bar phrase comes home to the key's root. Over the IV chord the scale's 7th comes
down a semitone (A♭ over E♭ in B♭), so the tunes follow the chord. Every long or held note is a chord tone (over the
V7 its 7th too); other notes only pass by, short. Only a break or SEL moves the key. The 2nd voices play in thirds (a
tenth for the baritone) under the tune, and take the nearest chord tone on a held note.

## The four musicians (complexity 1 to 5)

| Level | Tuba | Baritone | Accordion | Clarinet |
| --- | --- | --- | --- | --- |
| 1 | root on the one | long tones | held chords | long tones |
| 2 | root + fifth *(start)* | oom-pah *(start)* | chords on the off-beats *(start)* | harmony, a chord tone above the tune |
| 3 | + lifts into each phrase | oom-pah + pickups | bass notes + chords on the off-beats | **solo** with runs *(start)* |
| 4 | + pickup on every beat 4 | 2nd voice (a tenth below the tune) | 2nd voice (a third below) | solo with more runs |
| 5 | walking eighths | the tune, an octave down | | **virtuoso**: long runs |

Knob 3 (v0.4):

| Level | Knob 3 |
| --- | --- |
| 1 | accordion: long held chords *(start)* |
| 2 | accordion: 2nd voice, a third below the tune |
| 3 | accordion: the tune in thirds |
| 4 | trombone: in parallel thirds and sixths with the clarinet's runs, against it on long notes and phrase ends |
| 5 | trombone: the same, now and then sliding into a note |
| 6 | trombone showboat: freer counter-lines, glissandi up into the beat, a "wah-wah" drop at the phrase ends |

The clarinet's **virtuoso** level plays runs of 2 to 4 bars in eighths and sixteenths (scales, arpeggios, turns,
trills) every other phrase. They follow the chord changes, always end on a chord tone, and are followed by a short
held note or rest.

## Screen

- Top line: volume, the cowbell (speaker mode), tempo (it dims to the slower tempo in a big break) and key (Gm in
  minor).
- Top half: the four musicians in knob order, each in its own colour (tuba blue, baritone green, accordion red,
  trombone purple, clarinet yellow), with one small note above it per complexity level (none = silent; the
  trombone's 4 to 6 show as 1 to 3). In a break: PROST! and two mugs instead. Each flashes darker when it
  plays a note. A thin line under the notes: that instrument's volume, while GLO has it.
- Middle: what the band is doing (INTRO, PLAYING, BREAK TO E♭ NEXT BAR, NEW KEY NEXT BAR, OUTRO ..), then the chord
  knob's five places (filled = sounding, framed = coming at the next bar; the four side ones sit a little higher).
- Bottom: the reverb's mountain (lower left) with the beat light next to it (a big flash on 1, a medium one on 4 in
  6/8, small ones on the other beats), the key (and the key a break or SEL goes to, framed), and EDIT's beer glass
  (lower right).

## Lights

- In the dark, every button that does something glows faintly (the start screen: PLAY, OCT−, OCT+, SAVE, GLO, ARP,
  EDIT, LFO, FX, HOME; playing: OCT−, OCT+, SEL, GLO, ARP, EDIT, LFO, FX, HOME). The special lights shine brighter on
  top: SEL breathing while it can change the key, an OCT lit for its break, GLO lit while an instrument has MASTER,
  SAVE breathing while it must be held, ARP lit in speaker mode, LFO lit while the crowd claps (breathing after 16
  bars without), FX lit while held, HOME lit while held (start screen) or in pleasure mode. Each LED has one colour,
  so there is no red or amber.
- PLAY lights green while the band plays; its own light comes on when the outro is coming.
- The keys light up with the notes of every instrument at level 4 or 5 (just for show), folded into F3 .. G5; while
  the singer sings, with her own keys instead.

## The tunes and the turns (v0.5)

- The soloist's tune is a **motif** of one or two bars, developed over a period of 8, 12 or 16 bars: repeated, moved
  up or down the chord, answered (turned upside down), cut in half, given a new rhythm, and closed on an open or a home
  note. Each motif comes twice (a strain and its repeat, as in a polka's A A B B); after every break a new one. In
  minor the motifs fall and sigh, and the harmonic minor now and then runs down through its augmented second.
- **Taking turns**: the melody instruments at their own top level (the clarinet at 5, knob 3 at 6 (the trombone
  showboat), the baritone at 5) take turns when two or three of them are there: call and response in the first half
  of a period, turns of two bars in the second, everyone on its last bar, and a fill only at a phrase's end by the
  one who leads next. While one leads the others hold long tones (the baritone its oom-pah). The others, below their
  top level, do their own thing as before.

## What changed in v0.5 (bug fixes and pre-release additions)

- Bug fixes: the installer's cow walks steadily (to 45 % while the FM-1 reads the firmware, then at an even pace by
  the clock while it writes and restarts, trotting the last bit to 100 %); MASTER's top is the old 60 %.
- The tunes as motifs, and the top-level soloists taking turns (above).
- EDIT: click through the modes, taken 1.5 s after the last press, with a 2-beat lead-in.
- Hidden chords on the low F and F♯.
- Five intros; the black keys OP6 .. POLY pick one before PLAY.
- Tempo down to 80 BPM.
- The idle village on the start screen; the meter on the cow a little bigger.

## What changed in v0.41 (bug fixes)

- The yodel: much faster (ten flips a second, at any tempo; it used to follow the beat), a hard jump up to the
  octave and back with no glide, "aah" below and "ee/eh" on top, bright like a yell.
- The singer sings "aah" on every key (no more muffled "ooh"), a little louder high and rising (about ±4 dB over the
  keys, ±2 dB up or down).
- The trombone is half as loud again (+3.5 dB), in speaker mode too.
- Pleasure mode shows the scenes one after the other instead of at random.
- The beat light by the mountain comes on 20 ms early, in time with what you hear (the screen lagged the sound).
- The buttons' faint glow is 15 % brighter.
- EDIT on the start screen: a big beer glass with the mode's name, in bigger letters, while it is held and 2 s after.
- The parallel minor (broken glass) is gone: five harmony modes. A slot saved with it loads the harmonic minor.
- Three intros, taking turns.

## What changed in v0.4

- Knob 3: the accordion (1 to 3) or the new trombone (4 to 6), with slides and showboat glissandi.
- The clarinet's virtuoso runs at level 5.
- The singer on the keys (aah / ooh, vibrato, yodel; FX held: yodel at once).
- The beer tent: claps on LFO, "Hey!" with LFO held, "Prost!" on every break.
- Six harmony modes on EDIT, from the home key to the parallel minor, shown as beer glasses.
- Pleasure mode on HOME: nine dancing scenes.
- Speaker mode moved to ARP, with a cowbell on the screen.
- The outro slows down and holds its last chord.
- Reverb 7 and 8: the hall drops back to a moderate room so the echoes stay clear; 9 and 10 build it up again.
- The screen: the beat light next to the mountain, the side chords a little higher, the beer glass in the corner.
- The installer page: the version in the title, the small print under the Install button.
- The sounds besides the band (the singer, "Hey!", "Prost!", the claps) are made by the FM-1 itself: it has no way to
  play recordings, so "Prost!" and "Hey!" are synthesised voices.

## What changed in v0.31 (bug fixes and adjustments)

- Installer: the cow walks above the Install button and follows the real progress. It reaches 100 % and says
  "Fertig! Safe to unplug" only after the FM-1 has restarted and reported back; until then the page says not to
  unplug, and says clearly if the FM-1 does not come back.
- The faint button glow is brighter.
- Speaker mode on FX (louder brass, a fuller sound on the built-in speaker).
- HOME held 3 s resets the settings (HOME + SAVE: the slots too).
- Clarinet and accordion: held notes and the ends of runs land on chord tones (no more held 6ths or hanging on the
  II), and over the IV chord the tunes use its scale. Calmer accordion at levels 1 to 3.
- Reverb: 0 dry, 1 a room, a hall growing to a big hall at 6, echo from 7; the start is 3. Slots saved with v0.3
  keep their sound (their reverb is moved to the new scale).
- Breaks are 2 bars: the stop hit and a fill, then the new key's V7.

## What changed in v0.3

- The start screen with the meter and five save slots; 3/4 and 6/8; the 4-bar crescendo intro.
- Breaks (OCT+ / OCT−, held: no key change) and SEL's quiet key change, in any of the twelve keys.
- Volume per instrument (GLO + MASTER), reverb and echo on PRESETS.
- The mountain, the beat light, the key coming; the dark-room glow and the keys' light show.
- The installer page: the Alps, a cow walking across as the progress bar, "Fertig!".

## What changed in v0.21 (bug fixes and adjustments only)

- Tuba: a new bass patch with "oomph", shorter notes, a little higher, and much louder (+13.5 dB, about 23 dB more
  through a small-speaker filter).
- Baritone: louder (+5.5 dB).
- Tunes anchored in the key (see above): the clarinet, the accordion's solo and the 2nd voices.
- Accordion rhythms set apart from the oom-pah.
- Chord-change lead-ins you can hear; the band stays on the current chord until the bar line.

## Under the hood

- `firmware/src/polka.c`: the band. Felucca's step sequencer runs (four tracks of sixteenths; the band counts its own bars in the meter) and
  the band writes every step the moment it starts.
- `firmware/src/polka_ui.c`: the controls, screens and LEDs (replaces Felucca's UI when `POLKA_FM=1`, the default;
  `POLKA_FM=0` builds plain Felucca). The save slots live in project slot 1's flash, which Polka-FM does not use
  otherwise.
- `tools/gen_polka_art.py`: the start screen's picture (120 x 120 pixel art, shown at 2x; also the installer page's).
- `firmware/src/polka_sound.c`: the singer, the claps, "Hey!" and "Prost!" (the VOICE engine's formant voice and
  filtered noise), added to the mix after the band.
- `firmware/src/polka_scenes.c`: pleasure mode's scenes.
- `tools/gen_fm6_patches.py` (`POLKA`): the five FM patches (with the trombone). The tuba is a round, punchy bass (a soft puff at the
  attack, then a warm body with the low harmonics a small speaker needs to imply the bass) and plays roughly from
  B♭1 to F3.
- Polyphony: tuba, baritone, clarinet and trombone are one voice each; the accordion plays at most three notes. The
  band shares seven of the FM-1's eight voices; the singer has the eighth.
- `tests/polka_render.c` (v0.5: f g h i in a script are the hidden chords, BPM=80 .. 140 in the environment the
  tempo): plays the band on a computer through the firmware's own code and writes a WAV (checks: no
  clipping, at most 8 voices, the outro stops the band, nothing left hanging, every break lands in its key), in any
  meter and reverb.
- `tests/polka_ui_test.c`: the whole firmware through the browser emulator's code (`web/emu`), played with the
  panel's gestures: the start screen, the slots in flash, the breaks, SEL, MASTER per instrument, the LEDs; it can
  write the session's sound and screenshots.
