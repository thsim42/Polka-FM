# Polka-FM controls (v0.1)

Polka-FM turns the FM-1 into a four-piece polka band in B-flat: **clarinet, accordion, baritone horn and tuba**.
No menus, no pages. Turn it on, press PLAY.

```
 MASTER   SELECT          KNOB 1    KNOB 2     KNOB 3    KNOB 4
 volume   tempo           clarinet  accordion  baritone  tuba

 PRESETS  ALGORITHM
 (unused) chord
```

| Control | What it does |
| --- | --- |
| **MASTER** (top left) | Volume of the whole band |
| **SELECT** (top right) | Tempo, 100 to 140 BPM (starts at 120) |
| **ALGORITHM** (bottom right) | The chord. Middle **B♭** (I, home). Turn left: **F7** (V, tension). Turn right: **E♭** (IV, lift). It stops at both ends, so one click back always brings you home. Changes land on the next beat. |
| **PRESETS** (bottom left) | Not used in v0.1 |
| **KNOB 1–4** | One musician each. Turn up through four steps (below). Changes land on the next sixteenth. |
| **PLAY**, stopped | A 2-bar intro, then the band plays |
| **PLAY**, playing | A 4-bar outro from the next bar line, always ending on B♭ |
| **PLAY**, held 0.6 s | Stop at once |
| Keys, other buttons | Nothing in v0.1 |
| **OCT− + OCT+** held 5 s | Update mode (for installing firmware), as in Felucca |

## The four musicians

| Knob | Instrument | 0 | 1 | 2 | 3 |
| --- | --- | --- | --- | --- | --- |
| 1 | Clarinet | off | long tones | harmony (a third above the tune) | **solo**: the tune with runs *(start)* |
| 2 | Accordion | off | **oom-pah** chords on the offbeats *(start)* | 2nd voice (a third below the tune) | solo: the tune in thirds |
| 3 | Baritone | off | **oom-pah** on the offbeats *(start)* | 2nd voice (a tenth below) | the tune, an octave down |
| 4 | Tuba | off | **bass**: root and fifth on the beats *(start)* | bass with lifts into each phrase | walking eighths |

The tune is built from a set of polka phrases (16 bars before it repeats) and follows whatever chord you pick.
The intros (3) and outros (3) take turns each time you press PLAY.

## Screen

The tempo at the top, then what the band is doing (PRESS PLAY, INTRO, PLAYING, OUTRO NEXT BAR, OUTRO), the three
chords with the current one highlighted, and each musician's level. PLAY lights green while the band plays and its
own light comes on when the outro is coming.

## Under the hood

- `firmware/src/polka.c`: the band. Felucca's step sequencer runs (four tracks, one 2/4 bar of sixteenths each) and
  the band writes every step the moment it starts, so the knobs answer at once.
- `firmware/src/polka_ui.c`: the controls, screen and LEDs (replaces Felucca's UI when `POLKA_FM=1`, the default;
  `POLKA_FM=0` builds plain Felucca).
- `tools/gen_fm6_patches.py` (`POLKA`): the four FM patches.
- Polyphony: clarinet, baritone and tuba are one voice each; the accordion plays at most three notes. Six of the FM-1's
  eight voices at most, with room for release tails.
- `tests/polka_render.c`: plays the band on a computer through the firmware's own code and writes a WAV
  (checks: no clipping, at most 8 voices, the outro stops the band, nothing left hanging).
