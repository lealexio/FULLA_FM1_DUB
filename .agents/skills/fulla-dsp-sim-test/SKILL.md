---
name: fulla-dsp-sim-test
description: >-
  Build, test, and cross-compile FULLA FM1 DUB's portable C11 core/ modules
  (machines, echo/reverb FX, ARP/SEQ, CRC32 storage, fullanet v1 SysEx, engine,
  and 240x240 RGB565 strip compositor) on PC via WSL2 CMake and for pi32v2.
  Use whenever modifying anything inside fulla-fm1-dub/core/ or platform/sim/.
---

# FULLA Core DSP, Simulator & Cross-Compile Test

Keep `fulla-fm1-dub/core/` strictly portable C11: zero JieLi/SDK headers, zero `malloc`, English only, native 24 kHz stereo (`int16_t` delay buffers).

## Steps

1. **Build and run the PC simulator & self-tests in WSL2:**
   ```powershell
   wsl -d Ubuntu -- bash -c 'cd <repo-wsl-path>/fulla-fm1-dub && cmake -S . -B build -DCMAKE_C_FLAGS="-Wall -Wextra -Wpedantic" && cmake --build build && ./build/fulla_sim_demo'
   ```
   Verify:
   - Zero compiler warnings under `-Wall -Wextra -Wpedantic`.
   - `Self-tests PASSED: storage CRC32, fullanet v1 SysEx, UI 32-row strip equivalence`.
   - Check `clips` count reported by `fulla_sim_demo` stays low/controlled.

2. **Inspect rendered WAV metrics (when audio DSP changed):**
   Use a short Python `wave`/`struct` command in WSL2 to verify `24000 Hz`, `2 ch`, `16-bit`, expected duration, peak `< 0.99`, and healthy RMS on `fulla_demo_24k.wav` (or `njd_test_24k.wav`).

3. **Inspect rendered UI screenshots (when `core/ui/` changed):**
   Convert `ui_njd.bmp`, `ui_syn.bmp`, `ui_lick.bmp`, `ui_pre.bmp` to PNG (or verify strip equivalence passed) and inspect visually with `read_file`. Confirm top bar, animated center view, oscilloscope, and bottom FX/knob bars stay crisp and unclipped.

4. **Verify standalone `pi32v2` cross-compilation (`libfulla_wl82.a`):**
   ```powershell
   wsl -d Ubuntu -- <repo-wsl-path>/fulla-fm1-dub/platform/wl82/build.sh
   ```
   Confirm zero errors and zero warnings across all `core/` modules under `-target pi32v2 -mcpu=r3 -mfprev1 -Oz -Wall -Wextra`.

5. **Shell reminder on Windows:**
   Keep WSL2 `bash -c` invocations simple (no PowerShell `&&` or `<<` heredocs; put multi-line scripts in `.sh` or `.py` files).
