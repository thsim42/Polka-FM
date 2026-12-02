# Polka-FM controls (v0.2)

Polka-FM turns the FM-1 into a four-piece polka band: **tuba, baritone horn, accordion and clarinet**.
No menus, no pages. Turn it on, press PLAY.

```
 MASTER   SELECT          KNOB 1    KNOB 2     KNOB 3     KNOB 4
 volume   tempo           tuba      baritone   accordion  clarinet

 PRESETS  ALGORITHM       OCT-  OCT+
 (unused) chord           key down / up
```

| Control | What it does |
| --- | --- |
| **MASTER** (top left) | Volume of the whole band |
| **SELECT** (top right) | Tempo, 100 to 140 BPM (starts at 120) |
| **ALGORITHM** (bottom right) | The chord, five places: **low IV, low V7, I (root), high IV, high V7**. In B♭: low E♭, low F7, B♭, high E♭, high F7. Turning right also moves the tuba and baritone higher and the accordion lower (and the reverse to the left). Stops at both ends. |
| **OCT− / OCT+** | Re-anchor the key: F ← B♭ → E♭ (B♭ always in the middle). Everything follows. Holding both 5 s is still update mode. |
| **KNOB 1–4** | One musician each: off, then complexity 1 to 5 |
| **PLAY**, stopped | A 2-bar intro, then the band plays |
| **PLAY**, playing | A 4-bar outro from the next bar line, ending on the key's home chord |
| **PLAY**, held 0.6 s | Stop at once |
| **PRESETS**, keys, other buttons | Nothing yet |

## When a chord or key change lands

Changes land on the **next bar line** (a bar of 2/4 = four eighth-note beats). The knob counts as released once it
rests for 0.15 s.

- Released **before beat 3**: beats 3 and 4 lead into the new chord (the tuba walks to the new root, the melody runs
  into it, the offbeat chord on beat 4 is already the new one).
- Released **before beat 4**: a quick lead-in on beat 4 only.
- Released **during beat 4**: the change just lands on the next bar.

## The four musicians (complexity 1 to 5)

| Level | Tuba | Baritone | Accordion | Clarinet |
| --- | --- | --- | --- | --- |
| 1 | root on the one | long tones | held chords | long tones |
| 2 | root + fifth *(start)* | oom-pah *(start)* | oom-pah chords *(start)* | harmony, a third above |
| 3 | + lifts into each phrase | oom-pah + pickups | bass notes + chords | **solo** with runs *(start)* |
| 4 | + pickup on every beat 4 | 2nd voice (a tenth below the tune) | 2nd voice (a third below) | solo with more runs |
| 5 | walking eighths | the tune, an octave down | the tune in thirds | hot solo (every other phrase an octave up) |

## Screen

- Top line: volume, tempo and key.
- Top half: the four musicians in knob order, each in its own colour (tuba blue, baritone green, accordion red,
  clarinet yellow), with one small note above it per complexity level (none = silent). Each flashes darker when it
  plays a note.
- Bottom half: what the band is doing, the chord knob's five places (filled = sounding, framed = coming at the next
  bar), and the three keys (same marking).
- PLAY lights green while the band plays; its own light comes on when the outro is coming.

## Under the hood

- `firmware/src/polka.c`: the band. Felucca's step sequencer runs (four tracks, one 2/4 bar of sixteenths each) and
  the band writes every step the moment it starts.
- `firmware/src/polka_ui.c`: the controls, screen and LEDs (replaces Felucca's UI when `POLKA_FM=1`, the default;
  `POLKA_FM=0` builds plain Felucca).
- `tools/gen_fm6_patches.py` (`POLKA`): the four FM patches.
- Polyphony: tuba, baritone and clarinet are one voice each; the accordion plays at most three notes. Six of the
  FM-1's eight voices, plus release tails.
- `tests/polka_render.c`: plays the band on a computer through the firmware's own code and writes a WAV (checks: no
  clipping, at most 8 voices, the outro stops the band, nothing left hanging). The browser emulator (`web/emu`) runs
  Polka mode too.
