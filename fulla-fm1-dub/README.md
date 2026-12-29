# FULLA FM1 DUB

Open-source custom firmware for the **M-VAVE FM-1** (JieLi **AC7911B / WL82**, dual-core `pi32v2`).

See the root [README.md](../README.md) for screenshots, controls, and release downloads.

- **Audio:** 24 kHz stereo DSP with native 24 kHz `int16_t` delay buffers
- **v1 Machines:** `NJD` (NJD Siren), `SYN` (Synare), `LICK` (Lickshot), `PRE` (Bluetooth Preamp + 4-band isolator)
- **Connectivity:** Bluetooth Audio (A2DP Sink SBC) active; USB WebMIDI (`fullanet v1`) studio/updater planned
- **UI:** 240×240 animated center view with top/bottom parameter bars
- **License:** [MIT](../LICENSE)

## Directory Layout

```text
fulla-fm1-dub/
├── core/                  # Pure portable C11 (zero JieLi dependencies)
│   ├── fulla_types.h      # Global constants, IDs, shared structs
│   ├── dsp/               # Shared DSP helpers (tanh, DC blocker, filters)
│   ├── engine/            # Engine orchestration, repeat & UI snapshot
│   ├── fx/                # Tape / Sync / Ping-Pong Echo & Spring / Hall Reverb
│   ├── machines/          # Machine vtable + NJD, SYN, LICK, PRE
│   ├── protocol/          # fullanet v1 7-bit SysEx codec + CRC
│   ├── seq/               # Arpeggiator & 16-step loop
│   ├── storage/           # CRC32-checked preset packing
│   └── ui/                # 240×240 RGB565 strip compositor, sprites & boot logo
├── platform/
│   ├── sim/               # Desktop simulator, offline WAV renderer & CTest suite
│   └── wl82/              # JieLi fw-AC79_AIoT_SDK adapter (WSL2)
├── tools/                 # Asset generators & safe FM-1 Flash / .fwsc builders
└── docs/
    └── FM1_HARDWARE_MAP.md
```

## Quick Start (PC)

```bash
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

See [platform/wl82/README.md](platform/wl82/README.md) for WSL2 + FM-1 cross-compilation instructions.
