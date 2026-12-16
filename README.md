# Polka-FM 1.0

Polka-FM turns the M-VAVE FM-1 into a polka machine. It is a fork of Felucca (below). It installs on every FM-1, old and new flash chip alike, from the web page below.

- **Install:** plug in the FM-1 and open <https://thsim42.github.io/Polka-FM/> in Chrome or Edge ([details](INSTALL-TEST-BUILD.md))
- **Controls:** see [POLKA.md](POLKA.md). Short version: on the start screen OCT−/OCT+ pick the meter (4/4, 3/4, 6/8), ALGORITHM a save slot, SAVE saves, HOME held resets. Playing: MASTER volume (GLO: per instrument), SELECT tempo (80–140), PRESETS reverb, ALGORITHM chord (five places, with register; low F or F♯ held: hidden chords), OCT+/OCT− breaks into the trio and back home, SEL a quiet key change, KNOB 1–4 tuba / baritone / accordion or trombone / clarinet, PLAY intro / outro (hold to stop; before PLAY the black keys OP6 .. POLY pick one of five intros), ARP speaker mode for the built-in speaker, EDIT harmony mode (five beer glasses), LFO claps (held: "Hey!"), FX held yodel, HOME pleasure mode (dancing scenes), and the keys play the singer. REC keeps the song you just played in one of five beer bottles (PLAY on a full one plays it again), and a MIDI keyboard on TRS MIDI IN plays the singer (channel 1) or takes over an instrument (channels 2–5).
- Every push is built by GitHub Actions (`.github/workflows/build.yml`); the firmware is under the run's *Artifacts*.
- **Releases** are built and signed on GitHub by the FM-1 Firmware Hub's shared workflow (`.github/workflows/release.yml`): bump `POLKA_VERSION` in `firmware/src/polka.c`, then push a matching tag (`git tag v1.0 && git push origin v1.0`). The release gets `polka-fm-<version>.fwsc`. Never replace that file by hand.
- **Identity:** Polka-FM answers as `FM-1_976552` followed by its version's digits (`FM-1_97655210` is 1.0), its own number, so the [FM-1 Firmware Hub](https://thefirmwarehub.com/) can tell it from other Felucca forks. It uses Felucca's update loader, so you can leave it again by installing any other firmware.

## Your saved work when you switch firmware

Back up first, with the backup of the firmware you are on now.

- Polka-FM keeps its five save slots in Felucca's project slot 1, and its five beer bottles (songs) in Felucca's project slots 2 to 4 and its two user preset banks.
- It reads only its own saves. Projects that Felucca or a Felucca fork left there stay untouched until you **SAVE** a slot or keep a song in a bottle in Polka-FM: then that one is overwritten.
- Going back to Felucca or another firmware: Polka-FM's slots and bottles may be ignored, or overwritten by that firmware. Firmwares that are not built on Felucca keep their data their own way and may not read Polka-FM's saves or keep them.

---

# Felucca

[![License: GPL-3.0-only](https://img.shields.io/badge/license-GPL--3.0--only-blue.svg)](LICENSE)

> Felucca is not actively maintained. I'm now developing [Fune](https://github.com/hugelton/Fune).

Felucca is open-source custom synthesizer firmware for the **M-VAVE FM-1**.

The FM-1 is the only supported hardware target. This project does not provide, maintain, or accept requests for ports to other devices or software platforms.

## Install

**Stable release: 1.8.4.** Connect your FM-1 by USB and use the [web installer](https://hugelton.github.io/Felucca/) in Chrome or Edge. The installer offers a way back to the official V15 or V16 firmware. Back up your projects and presets before changing firmware.

**Newer FM-1 flash.** Some newer FM-1 units use UC25HQ80 flash (JEDEC ID `0xB36014`). 1.8.2 and later recognise it. On such a unit, 1.8.1 and earlier cannot start an update; see the [1.8.2 release notes](https://github.com/hugelton/Felucca/releases/tag/v1.8.2) for the way back through the official V15.

## Project resources

- [Web installer](https://hugelton.github.io/Felucca/)
- [Web editor](https://hugelton.github.io/Felucca/webapp/editor/) ([source](https://github.com/hugelton/Felucca-WebApp))
- [Try it in your browser](https://hugelton.github.io/Felucca/webapp/try/): a demo of the firmware, no FM-1 needed
- [Manual and release notes](https://github.com/hugelton/Felucca/wiki/Home)
- [Building from source](BUILDING.md)
- [Issue tracker](https://github.com/hugelton/Felucca/issues)

The firmware uses [Felucca-Engines](https://github.com/hugelton/Felucca-Engines) (MIT) for its built-in sound engines and [felucca-bsp](https://github.com/hugelton/felucca-bsp) (MPL-2.0) for the FM-1 hardware layer. Neither repository implies support for Felucca on other hardware.

## Development and support

Felucca focuses on the FM-1. Third-party modifications and ports are independent projects and are not tested or supported here. Contributions are considered at the maintainer's discretion; no development schedule or ongoing support is promised.

Earlier ports to other platforms (a desktop with SDL2, a libretro core, PortMaster, the M5Stack CoreS3) are kept for research on the [research/platforms](https://github.com/hugelton/Felucca/tree/research/platforms) branch. They come with no guarantee or support; fork the repository to use them.

Felucca is developed with the assistance of AI coding agents (code, tests, documentation, translation, maintenance). Design, features, sounds and direction are the maintainer's or the community's; no generative AI is used for music, icons or artwork. See [On AI-Assisted Development and Responsibility](https://github.com/hugelton/Felucca/discussions/166).

## Credits and licence

Felucca is free software under [GPL-3.0-only](LICENSE); the Hügelton Sample Pack is CC0 1.0. The engines and hardware layer retain their own licences. See [CREDITS.md](CREDITS.md) and [LICENSING.md](LICENSING.md).

M-VAVE and FM-1 are trademarks of their respective owners. Felucca is not affiliated with, endorsed by or supported by M-VAVE.

Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments
