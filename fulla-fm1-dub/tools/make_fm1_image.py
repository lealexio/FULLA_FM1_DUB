#!/usr/bin/env python3
"""
Build a safe, verified M-VAVE FM-1 (AC7911B / WL82) app-area image (0x04000+).

- Never modifies 0x00000-0x03FFF (m-bootloader remains 100% untouched).
- Computes exact JieLi sdfile CRC16-CCITT headers (verified bit-for-bit against real FM-1 backup).
- Applies JieLi 16-bit LFSR SFC block scrambling with the unit's chip_key (e.g. 0x980F).
- Re-verifies every CRC16 and round-trip SFC descrambling after generation.
"""

import argparse
import pathlib
import struct
import sys

from jieli_fmt import APP_BASE, crc16 as jl_crc16, make_jlfs_entry, sfc_transform

ENTRY_ADDR = 0x2000120


def make_entry(addr: int, length: int, attr: int, data_crc: int, name: bytes,
               res: int = 0xFF, idx: int = 0) -> bytes:
    return make_jlfs_entry(data_crc, addr, length, attr, res, idx, name.decode("ascii"))


def main() -> int:
    ap = argparse.ArgumentParser(description="Build FM-1 app-area image (0x04000+)")
    ap.add_argument("--app-bin", required=True, type=pathlib.Path)
    ap.add_argument("--backup-dec", required=True, type=pathlib.Path,
                    help="Decrypted FM-1 backup to preserve cfg_tool.bin & table tail")
    ap.add_argument("--chip-key", required=True, help="Hex chip key, e.g. 0x980F")
    ap.add_argument("--out-dir", required=True, type=pathlib.Path)
    args = ap.parse_args()

    chip_key = int(args.chip_key, 16)
    app_bin = args.app_bin.read_bytes()
    dec = args.backup_dec.read_bytes()

    # Preserve hardware-specific cfg_tool.bin and 0x4060..0x4120 tail from backup
    cfg_hdr = dec[0x4040:0x4060]
    _, _, cfg_addr, cfg_len, cfg_attr = struct.unpack_from("<HHIIB", cfg_hdr, 0)
    assert cfg_attr == 0x82, f"Unexpected cfg_tool.bin attr {cfg_attr:#x}"
    cfg_data = dec[APP_BASE + cfg_addr : APP_BASE + cfg_addr + cfg_len]
    mid_tail = dec[0x4060:0x4120]  # preserves exact stock descriptor / padding

    # Lay out app.bin at +0x120 (0x04120), cfg_tool.bin right after (4-byte aligned)
    app_rel_addr = 0x120
    cfg_rel_addr = app_rel_addr + len(app_bin)
    if cfg_rel_addr % 4 != 0:
        cfg_pad = 4 - (cfg_rel_addr % 4)
    else:
        cfg_pad = 0
    cfg_rel_addr += cfg_pad

    app_data_crc = jl_crc16(app_bin)
    cfg_data_crc = jl_crc16(cfg_data)

    e_app = make_entry(app_rel_addr, len(app_bin), 0x82, app_data_crc, b"app.bin")
    e_cfg = make_entry(cfg_rel_addr, len(cfg_data), 0x82, cfg_data_crc, b"cfg_tool.bin")

    body_after_head = e_app + e_cfg + mid_tail + app_bin + (b"\xFF" * cfg_pad) + cfg_data
    head_len = 0x20 + len(body_after_head)
    head_data_crc = jl_crc16(body_after_head)
    e_head = make_entry(ENTRY_ADDR, head_len, 0x83, head_data_crc, b"app_area_head")

    plain = bytearray(e_head + body_after_head)
    # Pad up to 4 KiB sector boundary with 0xFF (safe for flash sector write)
    if len(plain) % 4096 != 0:
        plain.extend(b"\xFF" * (4096 - (len(plain) % 4096)))

    scrambled = sfc_transform(bytes(plain), APP_BASE, chip_key)
    # Round-trip self-check
    assert sfc_transform(scrambled, APP_BASE, chip_key) == bytes(plain), "SFC round-trip failed!"
    assert jl_crc16(plain[0x02:0x20]) == struct.unpack_from("<H", plain, 0x00)[0]
    assert jl_crc16(plain[0x22:0x40]) == struct.unpack_from("<H", plain, 0x20)[0]
    assert jl_crc16(plain[0x42:0x60]) == struct.unpack_from("<H", plain, 0x40)[0]
    assert jl_crc16(plain[app_rel_addr : app_rel_addr + len(app_bin)]) == app_data_crc
    assert jl_crc16(plain[cfg_rel_addr : cfg_rel_addr + len(cfg_data)]) == cfg_data_crc
    assert jl_crc16(plain[0x20 : head_len]) == head_data_crc

    args.out_dir.mkdir(parents=True, exist_ok=True)
    p_dec = args.out_dir / "fulla_fm1_dub_app_area.decrypted.bin"
    p_enc = args.out_dir / f"fulla_fm1_dub_app_area_{chip_key:04X}.bin"
    p_dec.write_bytes(plain)
    p_enc.write_bytes(scrambled)

    sectors = len(plain) // 4096
    print(f"OK! Verified ALL 6 JieLi CRC16s + SFC round-trip (chip_key=0x{chip_key:04X})")
    print(f"  app.bin      : {len(app_bin)} bytes at +0x{app_rel_addr:x} (flash 0x{APP_BASE + app_rel_addr:05x})")
    print(f"  cfg_tool.bin : {len(cfg_data)} bytes at +0x{cfg_rel_addr:x} (preserved from FM-1 backup)")
    print(f"  Total region : {len(plain)} bytes ({sectors} x 4 KiB sectors: 0x04000-0x{APP_BASE + len(plain) - 1:05x})")
    print(f"  Decrypted    : {p_dec}")
    print(f"  Scrambled    : {p_enc}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
