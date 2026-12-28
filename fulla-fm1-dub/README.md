# FULLA FM1 DUB

Open-source custom firmware for the **M-VAVE FM-1** (JieLi **AC7911B / WL82**, dual-core `pi32v2`).

- **Audio:** 24 kHz stereo DSP with native 24 kHz `int16` delay buffers
- **v1 Machines:** `NJD` (NJD Siren), `SYN` (Synare), `LICK` (Lickshot), `PRE` (Bluetooth Preamp + 4-band isolator)
- **Connectivity:** Bluetooth Audio (A2DP Sink SBC + AVRCP) & USB WebMIDI (`fullanet v1`)
- **Updates:** Browser-based deployment via WebMIDI + `m-bootloader`
- **UI:** 240×240 animated center view with top/bottom parameter bars
- **License:** Open source (English only)

## Repository Layout

```text
fulla-fm1-dub/
├── core/                  # Pure portable C11 (zero JieLi dependencies)
│   ├── fulla_types.h      # Global constants, IDs, shared structs
│   ├── dsp/               # Shared DSP helpers (tanh, DC blocker, limiter)
│   └── machines/          # Machine vtable + NJD, SYN, LICK, PRE
├── platform/
│   ├── sim/               # Desktop simulator / offline WAV renderer
│   └── wl82/              # JieLi fw-AC79_AIoT_SDK adapter (WSL2)
└── web/                   # Browser WebMIDI detector / updater / studio
```

## Quick Start (PC)

```bash
cmake -S . -B build
cmake --build build
```

See [platform/wl82/README.md](platform/wl82/README.md) for WSL2 + FM-1 cross-compilation instructions.
