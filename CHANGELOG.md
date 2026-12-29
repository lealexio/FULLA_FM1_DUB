# Changelog

All notable changes to **FULLA FM1 DUB** are documented in this file.

## [0.1.1] - 2026

### Changed
- Revoiced `LICK` (Lickshot) to a Benidub-style dub laser drop and bumped firmware version to `0.1.1`.
- Tuned `LICK`, `GLIDER`, and default machine parameters; added on-screen `ARP` status feedback; removed the unused `SEQ` button mapping.
- Updated README release links and screenshots.

## [0.1.0] - 2026

### Added
- Initial open-source release of **FULLA FM1 DUB** for M-VAVE FM-1 (AC7911B / WL82).
- Portable C11 24 kHz stereo DSP `core/` (zero `malloc`, native 24 kHz `int16_t` delay buffers).
- Four machines: `NJD` (NJD Siren), `SYN` (Synare), `LICK` (Lickshot), and `PRE` (Bluetooth Preamp + 4-band full-kill isolator).
- Classic Bluetooth A2DP Sink (SBC) with `PAIR 60s` stage lock, dry-by-default routing, and momentary `ENV` echo throw.
- Tape / Sync / Ping-Pong Echo, Spring / Hall Reverb, per-machine rapid-fire trigger repeat, and Arpeggiator.
- 240×240 RGB565 strip UI compositor with boot splash, animated sprites, pre-master oscilloscope, and VU meter.
- PC simulator (`platform/sim/`), WL82 drivers (`platform/wl82/`), and safe Flash / `.fwsc` packaging tools (`tools/`).
