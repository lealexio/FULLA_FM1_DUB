---
name: fm1-build-and-package
description: >-
  Build the FULLA FM1 DUB firmware for M-VAVE FM-1 (AC7911B/WL82) in WSL2,
  verify critical ELF symbols/ISRs, and package a safe 1 MiB M-Flasher restore
  image preserving m-bootloader and the unit's chip_key. Use whenever asked to
  build, rebuild, package, or prepare a flashable FM-1 binary.
---

# FM-1 Build and Package

Follow these steps to produce a verified, safe-to-flash image without overwriting `m-bootloader` (`0x00000-0x03FFF`) or upper flash data (`0x93000-0xFFFFF`).

## Prerequisites

- WSL2 Ubuntu with `/opt/jieli/pi32v2/bin/clang` and `~/jieli/fw-AC79_AIoT_SDK`.
- A decrypted FM-1 backup (for `cfg_tool.bin` and table tail) and a 1 MiB backup that already contains `m-bootloader` (e.g. `<your-m-flasher-backup.bin>` + `.json`).
- Never modify files in `backups/` or `Documents\M-Flasher\backups\`.

## Steps

1. **Compile and link the WL82 firmware + extract `app.bin`:**
   ```powershell
   wsl -d Ubuntu -- <repo-wsl-path>/fulla-fm1-dub/platform/wl82/build_firmware.sh
   ```
   Confirm:
   - Exits `0` with `+LINKED ../../../../../cpu/wl82/tools/fulla_fm1_dub.elf`.
   - `.text` starts at `0x02000120` (flash `0x04120`).
   - `.text` + `.ram0_data` fits comfortably below `751 KiB`.

2. **Verify required ISR symbols are linked (not stripped by LTO):**
   ```powershell
   wsl -d Ubuntu -- bash -lc "/opt/jieli/pi32v2/bin/nm ~/jieli/fw-AC79_AIoT_SDK/cpu/wl82/tools/fulla_fm1_dub.elf | grep -E 'fulla_panel_isr|alnk0_isr|iis_irq_handler'"
   ```
   All three symbols MUST be present (`fulla_panel_isr` on Core 0 `TIMER5`, `alnk0_isr` + `iis_irq_handler` on Core 1 `ALNK0`).

3. **Build the SFC-scrambled app area (`0x04000+`) using the unit's `chip_key`:**
   ```powershell
   wsl -d Ubuntu -- python3 <repo-wsl-path>/fulla-fm1-dub/tools/make_fm1_image.py `
     --app-bin <repo-wsl-path>/fulla-fm1-dub/out/fulla_fm1_dub_app.bin `
     --backup-dec "<path-to-decrypted-backup.bin>" `
     --chip-key 0x980F `
     --out-dir <repo-wsl-path>/fulla-fm1-dub/out
   ```
   Confirm output prints `OK! Verified ALL 6 JieLi CRC16s + SFC round-trip (chip_key=0x980F)`.

4. **Assemble the 1 MiB M-Flasher restore image (`.bin` + `.json`):**
   ```powershell
   wsl -d Ubuntu -- python3 <repo-wsl-path>/fulla-fm1-dub/tools/make_fm1_restore_1m.py `
     --backup-bin <path-to-backup.bin> `
     --backup-json <path-to-backup.json> `
     --app-area-enc <repo-wsl-path>/fulla-fm1-dub/out/fulla_fm1_dub_app_area_980F.bin `
     --out-bin <repo-wsl-path>/fulla-fm1-dub/out/fm1-FULLA-FM1-DUB.bin
   ```
   Confirm output asserts both `0x00000-0x03FFF` (`m-bootloader`) and `0x93000-0xFFFFF` are `UNCHANGED bit-for-bit`, and report the generated `SHA-256` and path to the user.

5. **Flashing reminder:**
   - Instruct the user to hold `REC` at power-on to enter `m-bootloader` download mode.
   - Use **RESTORE FULL FLASH** (not *Install firmware package*, which expects `.fwsc`) with **Keep this unit's bootloader** checked.
   - Never flash `fulla_fm1_dub_jl_isd.bin` raw.
