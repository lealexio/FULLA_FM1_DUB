# Engineering Plan — **FULLA FM1 DUB** Firmware

> **Status:** Historical design plan — v0.1.1 shipped (see root `README.md` and `CHANGELOG.md` for current status)  
> **License / Model:** MIT Open Source (no code encryption, no DRM)  
> **Language:** English everywhere (UI, source code, comments, documentation, protocols)  
> **Target Hardware:** M-VAVE FM-1 (JieLi **AC7911B / WL82**, dual-core `pi32v2` @ 240 MHz, 1 MiB NOR Flash, CS4344 I²S DAC, 240×240 SPI TFT)  
> **Branding:** `FULLA FM1 DUB` (boot screen, Bluetooth device name, USB MIDI name)

---

## 1. Locked Design Decisions

| Area | Decision |
|---|---|
| **Model** | Open source, 100% local stats/diagnostics (no network telemetry) |
| **Language** | English only (UI, code, docs, CLI) |
| **Dev Environment** | Windows + WSL2 |
| **Architecture** | Hybrid (Option C): portable C11 `core/` (with PC simulator) + `fw-AC79_AIoT_SDK` (`platform/wl82/`) |
| **Bootloader** | **`m-bootloader`** (hardware button recovery menu + USB-MIDI firmware deployment) |
| **Debugging** | Closed enclosure only (on-screen diagnostics + USB logs, no soldered UART) |
| **Controls** | **Keyboard** plays notes/pitches for sirens & machines; **rotary encoders** control parameters |
| **Wireless (v1)** | **Bluetooth only** (no Wi-Fi in v1 → huge Flash & SRAM savings!) |
| **Bluetooth (v1)** | A2DP Sink (SBC) + AVRCP Absolute Volume + `PAIR 60s` stage lock; BLE MIDI / BLE Config optional |
| **Web Updates** | **Browser-based WebMIDI updater** — user plugs FM-1 via USB, opens website, auto-detects & flashes (zero drivers) |
| **USB Protocol** | **WebMIDI SysEx** (`fullanet v1`) for control, presets, diagnostics & flashing + optional USB CDC debug |
| **Audio Engine** | **24 kHz Stereo** (with `MONO` sound-system output switch) |
| **Delay / FX** | **24 kHz native** `int16` delay buffers (no resampling, warm dub tape character, long times in low RAM) |
| **v1 Machines (4)** | `NJD` (`NJD SIREN`), `SYN` (`SYNARE`), `LICK` (`LICKSHOT`), `PRE` (`BLUETOOTH PREAMP`) *(v2: `MELO`, `DIGI`, `PWR`)* |
| **Assets** | **Pure synthesis only** (no external sample packs required) |
| **Arp / Seq** | **Simple v1** (basic arpeggiator + simple 16-step siren loop) |
| **Screen UI (240×240)** | **Animated / illustrated center view** with **top bar & bottom bar** showing active FX & parameter values |

---

## 2. Hardware Platform Constraints (M-VAVE FM-1)

| Component | Spec | Engineering Impact |
|---|---|---|
| **SoC** | JieLi **AC7911B** (WL82 / AC791N, QFN-48) | Proprietary `pi32v2` instruction set |
| **CPU** | Dual-core 32-bit `pi32v2` up to 240 MHz, single-precision FPU + DSP | Core 0: system/BT/UI/USB; Core 1: real-time audio DSP |
| **Flash** | 1 MiB internal SiP SPI NOR (256 × 4 KiB sectors) | Plenty of room without Wi-Fi stack (~200–250 KiB saved!) |
| **Flash SFC** | Hardware `ENC` block scrambling (`chip_key` per chip) | Handled transparently by `m-bootloader` / flashing tool (hardware quirk, not code DRM) |
| **SRAM** | ~450–512 KiB usable | Removing Wi-Fi frees massive headroom for stereo delays, animations & BT stability |
| **Audio DAC** | External **CS4344** stereo 24-bit I²S DAC + internal mono speaker amp + 3.5 mm output | Running I²S at 24 kHz (or 2× zero-order/linear upsampled to 48 kHz if CS4344 clock requires it) |
| **Display** | 240×240 RGB565 SPI TFT | Tile/strip rendering (e.g. `240×32` DMA buffer = 15 KiB) enables smooth 30–60 fps animations in low RAM |
| **Controls** | Key matrix (with diodes & LEDs), buttons, rotary encoders | Decoupled through `hal_input` + guided `HARDWARE CALIBRATION` |
| **Power** | 3.7 V 2000 mAh Li-Po (3-pin with NTC) + USB | Battery level ADC, low-battery warning, thermal check |

---

## 3. Repository & Software Architecture

```text
fulla-fm1-dub/
├── core/                  # Pure portable C11 (zero JieLi dependencies)
│   ├── dsp/               # Oscillators, filters, saturators, DC blocker, limiter, arena
│   ├── machines/          # njd_siren, synare, lickshot, bt_preamp (4-band isolator)
│   ├── fx/                # echo (tape, sync, ping-pong) + reverb (spring, hall)
│   ├── seq/               # Simple arp + 16-step loop
│   ├── ui/                # 240x240 compositor, animations, top/bottom param bars, menus
│   ├── storage/           # Versioned binary serialization + CRC32 (presets, calib, config)
│   └── protocol/          # fullanet v1 (WebMIDI SysEx encoder/decoder)
├── platform/
│   ├── sim/               # Desktop simulator (miniaudio + SDL2 240x240 window)
│   └── wl82/              # JieLi fw-AC79_AIoT_SDK adapter (FreeRTOS SMP, BT, I2S, TFT, USB)
├── web/                   # Browser WebMIDI updater + preset manager + live monitor
└── tools/                 # Packaging scripts, DSP fuzz tests, font/sprite converters
```

### Build Strategy
- **Develop & iterate DSP + animations on PC** (`platform/sim/`) in seconds without flashing hardware.
- **Cross-compile for FM-1** inside WSL2 using `fw-AC79_AIoT_SDK` + JieLi `pi32v2` toolchain.
- **Deploy via browser** using WebMIDI (`web/`) communicating directly with **`m-bootloader`**.

---

## 4. Flash Map (1 MiB) & SRAM Budget

Removing Wi-Fi saves ~200–250 KiB of Flash and ~200+ KiB of SRAM — making **FULLA FM1 DUB** dramatically simpler, faster, and more reliable.

### 4.1 Flash Layout

| Partition | Address Range | Size | Purpose |
|---|---|---|---|
| `BOOT` *(protected)* | `0x00000 – 0x03FFF` | 16 KiB | **`m-bootloader`** (recovery menu + USB-MIDI update) |
| `APP_HEAD` | `0x04000 – 0x041FF` | 512 B | JieLi app table header |
| `APP_BIN` | `0x04200 – 0xBFFFF` | **~751 KiB** | Firmware (`core/` + BT stack + USB-MIDI + UI sprites/animations) |
| `CFG_TOOL` | `0xC0000 – 0xC0FFF` | 4 KiB | RF / crystal / SDK hardware config |
| `SETTINGS_VM` | `0xC1000 – 0xD8FFF` | **96 KiB** | Wear-leveled KV store: calibration, global settings, crash log |
| `PRESETS` | `0xD9000 – 0xE8FFF` | **64 KiB** | 64 user presets (8 banks × 8 slots) with CRC32 |
| `BTIF` | `0xE9000 – 0xEAFFF` | 8 KiB | Bluetooth pairing keys (up to 8 phones) |
| `BOOT_STATE` / `CRASH` | `0xEB000 – 0xECFFF` | 8 KiB | Boot mode flag, `crash_streak`, last crash registers |
| `FREE` | `0xED000 – 0xFFFFF` | **76 KiB** | Headroom for v2 machines (`MELO`, `DIGI`, `PWR`) & extras |

> **Estimated `APP_BIN` size (no Wi-Fi):** ~340–400 KiB total (~120 KiB RTOS/HAL/USB/TFT + ~100 KiB DSP/UI/sprites + ~140 KiB BT A2DP/AVRCP) — leaving **>350 KiB free** inside `APP_BIN`!

### 4.2 SRAM Budget (24 kHz Stereo)

| Runtime Mode | Radio | System + BT RAM | Free DSP Arena (approx.) | Delay Capacity (`int16` stereo @ 24 kHz) |
|---|---|---|---|---|
| **Synth Mode** | OFF | ~80 KiB | **~240 KiB+** | **~2.0–2.5 s stereo** (96 KiB/sec!) |
| **BT Preamp Mode** | BT Classic (A2DP + AVRCP) | ~180–210 KiB | **~120–150 KiB** | **~1.2–1.5 s stereo** (or 2.5 s mono) |
| **Safe / Update Mode** | OFF | ~60 KiB | 0 KiB | Audio muted, USB-MIDI active |

*(If free heap ever drops below threshold, gracefully fall back to `DRY ONLY - NO RAM` with a top-bar badge instead of crashing.)*

---

## 5. Dual-Core Real-Time Architecture

```mermaid
flowchart LR
    subgraph CORE0["Core 0 — System, BT, USB & UI"]
        UI["UI Compositor (240x240)<br/>Animations + Top/Bottom Bars"]
        IN["Input & LED Scanner<br/>(1 kHz debounce)"]
        BT["Bluetooth Stack<br/>A2DP Sink (SBC) + AVRCP"]
        USB["USB-MIDI (WebMIDI)<br/>fullanet v1"]
        STO["Flash KV Storage<br/>(copy-on-write)"]
        WDG["Watchdog Supervisor"]
    end

    subgraph IPC["Lock-Free Shared Memory"]
        CMDQ["SPSC Command Queue<br/>UI/MIDI -> Audio"]
        AUDQ["PCM Ring Buffer<br/>BT Decode -> Preamp"]
        STAT["Atomic Snapshot<br/>VU, scope wave, clip, CPU"]
    end

    subgraph CORE1["Core 1 — Audio DSP (24 kHz Stereo)"]
        SEQ["Simple Arp / 16-Step Loop"]
        ENG["Active Machine<br/>NJD | SYN | LICK | PRE"]
        FX["ECHO -> REVERB<br/>+ Soft Limiter"]
        I2S["I2S DMA -> CS4344"]
    end

    UI --> CMDQ
    IN --> CMDQ
    USB --> CMDQ
    BT --> AUDQ
    CMDQ --> SEQ
    CMDQ --> ENG
    AUDQ --> ENG
    SEQ --> ENG --> FX --> I2S
    ENG --> STAT
    FX --> STAT
    STAT --> UI
```

- **Sample rate:** **24 kHz stereo** internal DSP.
  - Note: If the CS4344 DAC clock tree or A2DP SBC (44.1 / 48 kHz) needs a hardware rate match, run **I²S at 48 kHz** and do a clean **2× linear/polyphase upsample** on output (and **2× decimate** on BT input) — negligible CPU cost, identical 24 kHz DSP budget, and rock-solid DAC/phone compatibility.
- **Block size:** **64 samples** (2.67 ms @ 24 kHz) for tight, punchy siren trigger response.
- **Zero `malloc`, zero Flash writes** on Core 1.
- **Safety:** DC blocker + Padé `tanh` soft-clipper + final output limiter to protect speakers & ears during dub self-oscillation.

---

## 6. Bluetooth & WebUSB/WebMIDI Strategy

### 6.1 Bluetooth Audio (`PRE` / `BLUETOOTH PREAMP` Mode)
- **Single-radio simplicity:** No Wi-Fi contention, no antenna conflict.
- **Option to test early:** Start BT stack cleanly on demand (entering `BT PREAMP` mode, or rebooting in <1 s between `SYNTH` and `BT PREAMP` if needed to guarantee maximum SRAM/stability).
- **Profiles:**
  - **A2DP Sink** (`SBC`: mono/dual/stereo/joint stereo, `max_bitpool` up to 53).
  - **AVRCP** (Absolute Volume synced bidirectionally with `PHONE VOL`; separate `MASTER` control).
  - **`AVDTP_DELAY_REPORT`** for lip-sync on videos/synths.
- **Live Sound-System Robustness:**
  - **Stage Lock (`PAIR 60s`)**: Just Works pairing, but discoverable *only* when the user explicitly presses `PAIR` (60 s window) — nobody in the crowd can hijack the preamp!
  - **Auto-reconnect** to last phone on entering BT mode (cancellable).
  - **Multi-phone DB** (up to 8 phones, LRU eviction, `FORGET ONE` / `FORGET ALL`).
  - **Clock drift compensation (`ppm`)**: subtle fractional resampling based on ring-buffer fill level so long DJ sets never click or drift.
  - **Selectable jitter profiles:** `LIVE` (~60–80 ms latency) and `STABLE` (~150–200 ms for crowded rooms).
  - **Disconnect diagnostics:** Log HCI disconnect reason (`page_timeout`, `connection_timeout`, `auth_failure`, etc.) in `GLO > STATS`.
  - **Optional v1.5 / v2:** **BLE MIDI** (wireless keyboard/clock/CC from phone/iPad/DAW).

### 6.2 Browser Auto-Update & Studio (`web/` — Zero Drivers)
Because the user selected **browser-based auto-deploy** + **`m-bootloader`**:
1. User plugs FM-1 into PC via USB.
2. User opens your static website (Chrome / Edge / Opera — **WebMIDI API**).
3. Site auto-detects **`FULLA FM1 DUB`** (or **`m-bootloader`** recovery mode) via MIDI ports.
4. Site checks latest version, lets the user click **Install / Update**, sends the firmware packet over **WebMIDI SysEx**, verifies checksum, and reboots into the new firmware automatically.
5. **Same web page** can also act as **FULLA STUDIO**: backup/restore presets, view crash logs & CPU/BT diagnostics, tweak parameters live.

### 6.3 USB Protocol (`fullanet v1` over WebMIDI SysEx)
Simple framed SysEx messages (ASCII/JSON or compact binary payload with CRC32):
- `hello` / `version` / `state` / `diag` / `stats` / `crashes`
- `machine <njd|syn|lick|pre>` / `preset <bank> <slot>` / `param <id> <val>` / `fx <id> <val>`
- `backup` / `restore` / `calib get|set|reset`
- `bt list|pair|forget|profile`
- `enter_bootloader` (switches straight into `m-bootloader` update mode for one-click web updates!)

---

## 7. v1 Machines (4) & DSP Chain

### 7.1 The 4 v1 Machines

| # | Name (`ID`) | Role | Modes | Encoders Page 1 | Encoders Page 2 (`SHIFT`) | Keyboard Behavior |
|---|---|---|---|---|---|---|
| 1 | **`NJD SIREN`** (`njd`) | Classic dub siren | `CLASSIC`, `DEEP`, `HIGH ALARM`, `GLIDER` | `PITCH`, `SPEED`, `SPAN`, `TONE` | `DRIVE`, `DIRT`, `LFO SHAPE`, `LEVEL` | Sets base pitch/note; `HOLD`/`FREEZE` supported |
| 2 | **`SYNARE`** (`syn`) | Dub percussion synth | `SYN DRUM`, `UFO`, `SYN SNARE`, `NOISE` | `TUNE`, `SWEEP`, `DECAY`, `MOD` | `NOISE`, `TONE`, `DRIVE`, `LEVEL` | Chromatic tuning / `DECAY KEY` |
| 3 | **`LICKSHOT`** (`lick`) | Sound-system hits & lasers | `DROP`, `RISE`, `BOOM`, `LONG` | `PITCH`, `DECAY`, `SPAN`, `DRIVE` | `TONE`, `DIRT`, `MOD`, `LEVEL` | Instant one-shot triggers pitched per key |
| 4 | **`BT PREAMP`** (`pre`) | Bluetooth audio + 4-band isolator | `FLAT`, `ISOLATOR`, `DUB CUT` | **`SUB`**, **`BASS`**, **`MID`**, **`TOP`** (*full kill* −∞ dB) | `PHONE VOL`, `ECHO SEND`, `REV SEND`, `MASTER` | Keys trigger dub throws / mute kills / quick FX |

*(Reserved for v2: `MELODICA` (`melo`), `DIGISIREN` (`digi`), `POWER SIREN` (`pwr`).)*

### 7.2 Performance Controls
- **Simple Arpeggiator (`ARP`)**: `UP`, `DOWN`, `RANDOM` synced to `BPM`.
- **Simple 16-Step Loop (`SEQ` / `REC` / `PLAY`)**: record/loop a siren or lickshot pattern synced to `BPM`.
- **Instant Dub Throws:** `ECHO!` & `REV!` momentary send buttons.
- **Octave Shift:** `OCT-` / `OCT+`.
- **Hold / Freeze:** `HOLD` sustains note; `FREEZE` locks delay tail.

### 7.3 FX Chain (`ECHO` → `REVERB`)
```text
Machine / BT Preamp ──┬──► Dry ──────────────────────────────┐
                      ├──► [ECHO SEND] ──► ECHO ──┬──► Wet ──┼──► MASTER ──► Limiter ──► Out
                      │                           └──► [ECHO>REV] ┐
                      └──► [REV SEND]  ───────────────────────────┴──► REVERB ──► Wet ──┘
```
- **Echo:** `TAPE ECHO` (wow/flutter `WEAR`, loop filter `COLOR`, soft tape saturation), `SYNC DELAY` (BPM subdivisions), `PING PONG` (stereo L/R, folds cleanly to mono).
- **Reverb:** `SPRING` (dispersive metallic dub spring), `HALL` (light 4-line FDN).
- **FX Controls:** `TIME`, `FDBK` (up to controlled self-oscillation), `COLOR`, `WEAR`, `SIZE`, `DAMP`, `ECHO>REV`, `MIX`.

---

## 8. Animated 240×240 UI Layout

Designed for **instant stage readability + fun visual identity**, using dirty-rect strip rendering (`240×32` DMA buffer):

```text
┌──────────────────────────────────┐  y = 0..27
│ NJD  P01  128 BPM   [BT] [BAT]   │  TOP BAR: Machine, Preset, BPM, BT/DRY/CLIP, Battery
├──────────────────────────────────┤  y = 28..195
│                                  │
│      ~ ANIMATED MACHINE ART ~    │  CENTER: Machine-specific animation / live oscilloscope
│    (siren wave, spinning tape    │  - NJD: pulsing siren beam / wave reacting to LFO
│     reels, laser bolt, EQ bars)  │  - SYN: expanding drum ring / UFO radar
│                                  │  - LICK: diagonal laser / drop spark
│                                  │  - PRE: 4-band animated isolator spectrum + BT pulse
│                                  │
│    [overlay bar on knob turn]    │  Popup readout when turning any encoder
├──────────────────────────────────┤  y = 196..239
│ ECHO: T 375ms F 68%  REV: SPR 42 │  BOTTOM BAR: Active FX & key parameter values
│ PITCH C3  SPD 4.2Hz  SPN 65%     │  (switches automatically on SHIFT or FX edit)
└──────────────────────────────────┘
```

### Additional Screens
1. **Boot Splash** (≤1 s): animated `FULLA FM1 DUB` logo + version.
2. **Global Menu (`GLO`)**: BT (`PAIR 60s`, `LIVE`/`STABLE`, `FORGET`), Audio (`MONO`/`STEREO`), `HARDWARE CALIBRATION`, `STATS` (CPU, xruns, free RAM, BT HCI reason, crash logs), `ENTER UPDATE MODE`, `FACTORY RESET`, `ABOUT`.
3. **Recovery / Safe Mode**: 1 crash → quick banner; 2 consecutive boot crashes → **Safe Mode** (audio muted, USB-MIDI active, `PLAY: RETRY`, `REC: UPDATE MODE`).

### LED Convention
- **`GREEN`**: Ready / playing / BT connected.
- **`AMBER`**: BT pairing (`PAIR 60s`) / `ECHO!` or `REV!` active / low battery / `DRY ONLY`.
- **`CYAN`**: `HOLD` / `FREEZE` / BT mode / `ARP` active / `SHIFT` page.

---

## 9. Persistence, Diagnostics & Anti-Brick

- **Binary format:** `F1DB` magic + `schema_version` + `length` + `payload` + **`CRC32`** (copy-on-write across 4 KiB sectors to survive battery cuts).
- **Stored items:** `calib.dat`, `global.dat`, 64 presets, `crash_log.dat` (last 4 crashes: `vec`, `pc`, `rets`, `sp`, `ms`, `task`, `boot_reason`).
- **Watchdog:** Monitors `audio_render`, `bt_stack`, `ui_loop`, `input_scan`.
- **On-device stats (no phone-home):** `cpu_pct`, `render_us_max`, `xruns`, `clips`, `heap_free/min`, BT ring-buffer fill, `drift_ppm`, last HCI disconnect code.
- **No-solder safety net:** **`m-bootloader`** + **Safe Mode** (double crash at boot) + **WebMIDI `enter_bootloader`** guarantee you can always reflash from a browser.

---

## 10. Roadmap (Phases 0 → 6)

| Phase | Goal | Deliverable / Done Criteria |
|---|---|---|
| **Phase 0 — Setup & Simulator** | Dev environment ready | WSL2 + `fw-AC79_AIoT_SDK` + `pi32v2` toolchain, repo structure, PC simulator (`miniaudio` + `SDL2` 240×240) playing sound & showing top/bottom bars |
| **Phase 1 — Hardware Bring-up** | Talk to FM-1 hardware | Verified `m-bootloader` + backup safe, exact GPIO/key/encoder/LED/TFT/I²S mapping, boot splash `FULLA FM1 DUB`, `HARDWARE CALIBRATION`, 440 Hz tone on CS4344, watchdog & Safe Mode |
| **Phase 2 — Core DSP & Animated UI** | First playable dub siren | Dual-core 24 kHz stereo engine + `dsp_arena` + limiter + **`NJD SIREN`** + **`TAPE ECHO`** + **`SPRING`** + animated center view + top/bottom FX bars + `ECHO!`/`REV!` |
| **Phase 3 — Remaining v1 Machines & Presets** | Full synth & performance | **`SYNARE`**, **`LICKSHOT`**, `SYNC DELAY`, `PING PONG`, `HALL`, `ECHO>REV`, simple `ARP` + 16-step `SEQ`, 64 presets + `SETTINGS_VM` |
| **Phase 4 — Bluetooth Preamp** | Wireless dub preamp | **`BT PREAMP`** (A2DP Sink SBC + AVRCP Absolute Volume, `PAIR 60s`, drift ppm, 4-band full-kill isolator, `LIVE`/`STABLE` profiles, HCI diagnostics) |
| **Phase 5 — WebMIDI Updater & Studio** | One-click browser deploy | `fullanet v1` over WebMIDI SysEx + static web app (`web/`) that auto-detects FM-1, deploys updates via `m-bootloader`, backs up presets & shows live diagnostics |
| **Phase 6 — Polish & Release v1.0.0** | Stage-ready release | Endurance tests (long BT sets, crash/recovery drill, battery life), size/CPU optimization, English user guide, GitHub open-source release |
