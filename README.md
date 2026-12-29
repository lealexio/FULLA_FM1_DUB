# FULLA FM1 DUB

[![Latest Release](https://img.shields.io/github/v/release/lealexio/FULLA_FM1_DUB?include_prereleases)](https://github.com/lealexio/FULLA_FM1_DUB/releases)
![Platform](https://img.shields.io/badge/Platform-M--VAVE%20FM--1%20(WL82)-blue)
![Language](https://img.shields.io/badge/Language-C11-orange)
![Sample%20Rate](https://img.shields.io/badge/Sample%20Rate-24%20kHz-green)
![License](https://img.shields.io/badge/License-MIT-brightgreen)

Open-source custom dub sound-system firmware for the **M-VAVE FM-1** (JieLi **AC7911B / WL82**, dual-core `pi32v2` @ 240 MHz, 1 MiB internal Flash, CS4344 I2S DAC, 240×240 ST7789 SPI TFT).

**[Download latest release (`fulla_fm1_dub.fwsc`)](https://github.com/lealexio/FULLA_FM1_DUB/releases)** — install via [M-Flasher](https://github.com/tidelands/m-flasher) (**FLASH FIRMWARE**).

## Screenshots

| Boot Splash | NJD Siren | Synare |
| :---: | :---: | :---: |
| ![Boot Splash](docs/images/splash.png) | ![NJD Siren UI](docs/images/njd.png) | ![Synare UI](docs/images/syn.png) |

| Lickshot | BT Preamp (4-Band Isolator) |
| :---: | :---: |
| ![Lickshot UI](docs/images/lick.png) | ![BT Preamp UI](docs/images/pre.png) |

## Features

- **24 kHz Stereo Pure-Synthesis DSP (`core/`):** Portable C11 with zero `malloc` and native 24 kHz `int16_t` delay buffers.
- **4 Sound Machines:**
  - `NJD` — Classic Dub Siren (`CLASSIC`, `DEEP`, `HIGH ALARM`, `GLIDER`)
  - `SYN` — Synare Percussion & UFO Synth
  - `LICK` — Benidub-style Lickshot dub laser drops & booms
  - `PRE` — 4-Band Full-Kill Dub Isolator Preamp (`SUB`, `BASS`, `MID`, `TOP`)
- **Bluetooth Audio (A2DP Sink SBC):** Plays live through the `PRE` 4-band isolator (and underneath `NJD`/`SYN`/`LICK`), 100% dry by default with momentary `ENV` hold-to-send into Echo/Delay, `PAIR 60s` stage lock on `SAVE`, and 341 ms jitter buffer with soft underrun fade.
- **Dub FX, Rapid-Fire & Arpeggiator:** Tape / Sync / Ping-Pong Echo, Spring / Hall Reverb, per-machine rapid-fire trigger repeat (`1-SHOT / 4 / 8 / 12 / 18 Hz` on `LFO`; defaults to `8 Hz` on `SYN` & `LICK`), and Arpeggiator (`OFF / UP / DOWN / RND`) with on-screen status badges.
- **Retro 240×240 UI:** Boot logo splash, animated pixel-art machines, triggered pre-master CRT oscilloscope, 21-LED VU meter, and live parameter bars.
- **Open & Safe Bootloader:** Uses `m-bootloader` (`0x00000-0x03FFF` protected) + `M-Flasher` / browser WebMIDI (`fullanet v1` SysEx + CRC32).

## Controls

| Control | Function |
|---|---|
| `SELECT` / `SEL` / `PLAY` | Switch machine (`NJD`, `SYN`, `LICK`, `PRE`) |
| `ALGORITHM` | Cycle machine mode (`MODE 1..4`) |
| `KNOB 1–4` | Active machine params (or Echo/Reverb when `FX` is toggled on) |
| `FX` / `EDIT` | Toggle `FX` knob page (`TIME / FDBK / ECHO / REV`) / Synth page `P1 ↔ P2` |
| `ENV` (hold) | Momentary Bluetooth → Echo/Delay throw (release to stop) |
| `LFO` | Cycle per-machine rapid-fire trigger (`1-SHOT`, `4 / 8 / 12 / 18 Hz`; defaults to `8 Hz` on `SYN` & `LICK`) |
| `OCT-` / `OCT+` | Adjust active machine level (`-5%` / `+5%`, `PRE` up to `+5.1 dB`) |
| `PRESETS` | Echo color (feedback low-pass tone) |
| `SAVE` | Open Bluetooth `PAIR 60s` pairing window |
| `REC` / `GLO` / `HOME` | Toggle `HOLD` / `MONO ↔ STEREO` / Jump to `NJD` |
| `ARP` | Cycle Arpeggiator (`OFF / UP / DOWN / RND`) |

## Repository Structure

```text
.
├── docs/
│   ├── PLAN_FULLA_AUDIO_FM1_DUB.md  # Original architecture & roadmap
│   └── images/                      # README UI screenshots
├── AGENTS.md                        # Build & hardware invariants
├── CHANGELOG.md                     # Release history
├── LICENSE                          # MIT License
└── fulla-fm1-dub/
    ├── core/                        # Portable C11 DSP, UI compositor, protocol, storage
    ├── platform/sim/                # PC simulator, WAV renderer & CTest unit tests
    ├── platform/wl82/               # AC7911B/WL82 drivers & SDK build scripts (WSL2)
    ├── tools/                       # Sprite/logo generators & FM-1 Flash image builders
    └── docs/FM1_HARDWARE_MAP.md     # Verified FM-1 pinout & control matrix
```

*Planned:* `fulla-fm1-dub/web/` (browser WebMIDI studio & updater using `fullanet v1`).

## Quick Start

### PC Simulator & Tests (WSL2 / Linux)

```bash
cd fulla-fm1-dub
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
./build/fulla_sim_demo
```

### FM-1 Firmware Build & Packaging (WSL2)

Requires `/opt/jieli/pi32v2/bin/` and `~/jieli/fw-AC79_AIoT_SDK`:

```bash
./fulla-fm1-dub/platform/wl82/build_firmware.sh
```

See [fulla-fm1-dub/docs/FM1_HARDWARE_MAP.md](fulla-fm1-dub/docs/FM1_HARDWARE_MAP.md) and [fulla-fm1-dub/platform/wl82/README.md](fulla-fm1-dub/platform/wl82/README.md) for verified pinouts, encoder mappings, and safe `M-Flasher` packaging instructions.

## License

This project is licensed under the [MIT License](LICENSE). See [CHANGELOG.md](CHANGELOG.md) for release notes.
