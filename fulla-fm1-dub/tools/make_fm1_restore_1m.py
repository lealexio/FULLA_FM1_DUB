#!/usr/bin/env python3
"""
Assemble a safe 1 MiB M-VAVE FM-1 restore image (.bin + .json) for M-Flasher.

- Preserves 0x00000-0x03FFF (m-bootloader 3.1) VERBATIM from your backup.
- Writes verified SFC-scrambled FULLA FM1 DUB app area at 0x04000-0x3DFFF.
- Clears stale app bytes 0x3E000-0x92FFF to 0xFF (keeps VM/BTIF/tail untouched).
- Emits matching .json with exact SHA-256 for M-Flasher "Restore full backup".
"""

import argparse
import hashlib
import json
import pathlib
import re
import sys

TOTAL_FLASH = 0x100000  # 1 MiB
APP_BASE = 0x04000
OLD_APP_END = 0x93000   # End of stock app region observed in backup


def read_fw_version() -> str:
    types_h = pathlib.Path(__file__).resolve().parent.parent / "core" / "fulla_types.h"
    if types_h.is_file():
        m = re.search(r'#define\s+FULLA_FW_VERSION\s+"([^"]+)"', types_h.read_text(encoding="utf-8"))
        if m:
            return m.group(1)
    return "dev"


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--backup-bin", required=True, type=pathlib.Path)
    ap.add_argument("--backup-json", required=True, type=pathlib.Path)
    ap.add_argument("--app-area-enc", required=True, type=pathlib.Path)
    ap.add_argument("--out-bin", required=True, type=pathlib.Path)
    ap.add_argument("--version", default=None, help="Firmware version label (defaults to FULLA_FW_VERSION)")
    args = ap.parse_args()

    bk = bytearray(args.backup_bin.read_bytes())
    meta = json.loads(args.backup_json.read_text(encoding="utf-8"))
    app_area = args.app_area_enc.read_bytes()

    assert len(bk) == TOTAL_FLASH, f"Expected 1 MiB backup, got {len(bk)}"
    assert len(app_area) % 4096 == 0, "app_area must be 4 KiB sector-aligned"
    assert APP_BASE + len(app_area) <= OLD_APP_END, "app_area exceeds safe region"

    # Build new 1 MiB image starting from backup
    out = bytearray(bk)

    # Clear old app area (0x04000..0x92FFF) to erased 0xFF, then insert FULLA app area
    out[APP_BASE:OLD_APP_END] = b"\xFF" * (OLD_APP_END - APP_BASE)
    out[APP_BASE : APP_BASE + len(app_area)] = app_area

    # Safety assertions: m-bootloader and upper flash MUST be identical bit-for-bit
    assert out[0x00000:0x04000] == bk[0x00000:0x04000], "m-bootloader region altered!"
    assert out[OLD_APP_END:TOTAL_FLASH] == bk[OLD_APP_END:TOTAL_FLASH], "upper flash altered!"

    args.out_bin.parent.mkdir(parents=True, exist_ok=True)
    args.out_bin.write_bytes(out)

    version = args.version or read_fw_version()
    sha = hashlib.sha256(out).hexdigest()
    meta["firmware"] = f"FULLA FM1 DUB {version}"
    meta["sha256"] = sha
    out_json = args.out_bin.with_suffix(".json")
    out_json.write_text(json.dumps(meta, indent=2) + "\n", encoding="utf-8")

    print(f"OK! Built 1 MiB M-Flasher restore image:")
    print(f"  Bootloader : 0x00000-0x03FFF -> {meta['bootloader']} (UNCHANGED bit-for-bit)")
    print(f"  App area   : 0x04000-0x{APP_BASE + len(app_area) - 1:05X} ({len(app_area)} bytes, chip_key={meta['chip key']})")
    print(f"  Erased gap : 0x{APP_BASE + len(app_area):05X}-0x{OLD_APP_END - 1:05X} (0xFF)")
    print(f"  Upper data : 0x{OLD_APP_END:05X}-0xFFFFF (UNCHANGED bit-for-bit)")
    print(f"  SHA-256    : {sha}")
    print(f"  BIN        : {args.out_bin}")
    print(f"  JSON       : {out_json}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
