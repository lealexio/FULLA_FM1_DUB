#!/usr/bin/env python3
"""
Package FULLA FM1 DUB (AC7911B / WL82) as an M-VAVE FM-1 .fwsc OTA package.

The output .fwsc follows the JieLi UFW + 20x0x30 interleaved identity format
accepted by the stock M-VAVE FM-1 USB-MIDI updater (M-UPGRADE / WebMIDI OTA).

Important safety notes:
- The OTA update loader only writes the app area (0x04000-0x92FFF); it never
  overwrites the bootloader/head area (0x00000-0x03FFF).
- A standalone RAM update loader binary (ota.bin, compressed payload <= 19456
  bytes / 0x4C00) must be supplied via --ota-bin.
- SDK assets (uboot.boot, cfg_tool.bin, cfg/eq_cfg_hw.bin) are read from the
  JieLi AC79 SDK checkout (--sdk or $AC79_SDK).
- Every CRC16 (XMODEM / CCITT-FALSE, poly 0x1021, init 0), SFC chip-key
  round-trip, and .fwsc marker stripping check is verified before writing.
"""

import argparse
import os
import pathlib
import struct
import sys

APP_BASE = 0x4000
APP_SLOT = 0x8DFBC
FLASH_SIZE = 0x93000
ENTRY_XIP = 0x02000120
DEFAULT_CHIP_KEY = 0x980F
DEFAULT_PRODUCT = "FM-1_900"
OTA_MAX_PAYLOAD = 19456  # 0x4C00: verified stock FM-1 step-1 staging limit

# JieLi SDK default flash header (plain, 30 bytes, without leading CRC16)
FLASH_HDR = bytes.fromhex(
    "20022f104cc900f00f001010a4ff4e5d0b41e0cd781dc856417fb367cf9f"
)
UFW_CHIP = b"AC791N"

FWSC_BLOCKS = 20
FWSC_BLOCK = 0x30
FWSC_KEEP = 0x2F


def _make_crc_table():
    table = []
    for i in range(256):
        c = i << 8
        for _ in range(8):
            c = ((c << 1) ^ 0x1021) if (c & 0x8000) else (c << 1)
        table.append(c & 0xFFFF)
    return tuple(table)


_CRC_TABLE = _make_crc_table()


def crc16(data: bytes, crc: int = 0) -> int:
    for b in data:
        crc = ((crc << 8) & 0xFFFF) ^ _CRC_TABLE[((crc >> 8) ^ b) & 0xFF]
    return crc


def enc_inplace(buf: bytearray, off: int, size: int, key: int = 0xFFFF) -> None:
    k = key & 0xFFFF
    for i in range(size):
        buf[off + i] ^= k & 0xFF
        k = ((k << 1) ^ (0x1021 if (k & 0x8000) else 0)) & 0xFFFF


def sfc_inplace(buf: bytearray, off: int, size: int, base: int, key: int) -> None:
    for i in range(0, size, 32):
        enc_inplace(buf, off + i, min(size - i, 32), key ^ ((off + i - base) >> 2))


def chipkey_decode(blob: bytes) -> int:
    s = sum(blob[:16]) & 0xFF
    if s >= 0xE0:
        s = 0xAA
    elif s <= 0x10:
        s = 0x55
    return sum(1 << i for i in range(16) if (blob[16 + i] ^ blob[15 - i]) < s)


def make_key_blob(key: int) -> bytes:
    d = bytearray([0x10] * 16) + bytearray(16)
    for i in range(16):
        d[16 + i] = d[15 - i] ^ (0x00 if ((key >> i) & 1) else 0xFF)
    raw = bytes(d)
    assert chipkey_decode(raw) == key
    return raw + struct.pack("<H", crc16(raw))


def make_jlfs_entry(dcrc: int, offset: int, size: int, flags: int, resvd: int,
                    index: int, name, fill: int = 0xFF) -> bytes:
    if isinstance(name, (bytes, bytearray)):
        nm = bytes(name)
        assert len(nm) == 16
    else:
        raw_name = name.encode("ascii") + b"\x00"
        if len(raw_name) > 16:
            raise ValueError(f"JLFS entry name too long: {name!r}")
        nm = raw_name + bytes([fill]) * (16 - len(raw_name))
    body = struct.pack(
        "<HIIBBH16s",
        dcrc,
        offset & 0xFFFFFFFF,
        size & 0xFFFFFFFF,
        flags,
        resvd,
        index,
        nm,
    )
    return struct.pack("<H", crc16(body)) + body


def read_sdk_file(sdk_root: pathlib.Path, rel: str) -> bytes:
    path = sdk_root / "cpu" / "wl82" / "tools" / rel
    if not path.is_file():
        raise SystemExit(
            f"Missing SDK file: {path}\n"
            f"Pass --sdk /path/to/fw-AC79_AIoT_SDK or set AC79_SDK."
        )
    return path.read_bytes()


def verify_ota_bin(ota: bytes, allow_oversize: bool) -> None:
    if len(ota) < 0x40:
        raise SystemExit(f"ota.bin too short ({len(ota)} bytes)")
    hdr_crc, data_crc, doff, dlen, attr = struct.unpack_from("<HHIIB", ota, 0)
    if crc16(ota[2:0x20]) != hdr_crc:
        raise SystemExit("ota.bin outer header CRC16 mismatch")
    if doff != 0x20 or doff + dlen > len(ota):
        raise SystemExit(f"ota.bin unexpected outer layout: doff=0x{doff:x}, dlen={dlen}, len={len(ota)}")
    if crc16(ota[doff : doff + dlen]) != data_crc:
        raise SystemExit("ota.bin outer payload CRC16 mismatch")
    if dlen > OTA_MAX_PAYLOAD and not allow_oversize:
        raise SystemExit(
            f"ota.bin compressed payload is {dlen} bytes (> {OTA_MAX_PAYLOAD} byte "
            "stock FM-1 step-1 staging limit). Pass --allow-oversize-ota only if "
            "targeting a custom loader."
        )
    name = ota[0x10:0x20].split(b"\x00", 1)[0].decode("ascii", "replace")
    print(f"  ota.bin      : {name!r}, attr=0x{attr:02X}, payload={dlen} B (limit {OTA_MAX_PAYLOAD} B) OK")


def build_flash_bin(app: bytes, sdk_root: pathlib.Path, chip_key: int) -> bytes:
    if len(app) > APP_SLOT:
        raise SystemExit(f"app.bin is {len(app)} B, exceeds APP_SLOT ({APP_SLOT} B)")

    spl = read_sdk_file(sdk_root, "uboot.boot")
    cfg_tool = read_sdk_file(sdk_root, "cfg_tool.bin")
    eq = read_sdk_file(sdk_root, "cfg/eq_cfg_hw.bin")

    # Stand-in boot head (never written by M-Flasher "FLASH FIRMWARE" or OTA loaders)
    spl_stored = bytearray(spl)
    enc_inplace(spl_stored, 0, min(16, len(spl_stored)), 0xFFFF)
    if len(spl_stored) > 16:
        enc_inplace(spl_stored, 16, len(spl_stored) - 16, 0xFFFF)
    isd = make_key_blob(chip_key) + b"[FULLA-FM1-DUB]\r\n"
    spl_off = 0xA0
    isd_off = spl_off + len(spl)
    if isd_off + len(isd) > APP_BASE:
        raise SystemExit(f"uboot.boot + isd_config overflow boot area (end=0x{isd_off + len(isd):x})")

    flash = bytearray(b"\xFF" * FLASH_SIZE)
    flash[spl_off : spl_off + len(spl)] = spl_stored
    flash[isd_off : isd_off + len(isd)] = isd

    top = (
        make_jlfs_entry(crc16(spl), spl_off, len(spl), 0x00, 0x00, 0, "uboot.boot")
        + make_jlfs_entry(crc16(isd), isd_off, len(isd), 0x02, 0x80, 0, "isd_config.ini")
        + make_jlfs_entry(0xFFFF, APP_BASE, 0xFFFFFFFF, 0x81, 0xFF, 0, "app_dir_head")
        + make_jlfs_entry(0xFFFF, 0xFF000, 0x1000, 0x12, 0x01, 0xFFFF, "key_mac")
    )
    head = bytearray(struct.pack("<H", crc16(FLASH_HDR)) + FLASH_HDR + top)
    for o in range(0, len(head), 32):
        enc_inplace(head, o, 32)
    flash[0 : len(head)] = head

    # App area (0x04000+), plaintext first then SFC-scrambled with chip_key
    app_padded = app + b"\xFF" * (APP_SLOT - len(app))
    blk = 0x120 + APP_SLOT + len(cfg_tool)
    area = bytearray(b"\xFF" * blk)
    area[0x120 : 0x120 + APP_SLOT] = app_padded
    area[0x120 + APP_SLOT : blk] = cfg_tool

    entries = b"".join([
        make_jlfs_entry(crc16(app_padded), 0x120, APP_SLOT, 0x82, 0xFF, 0, "app.bin"),
        make_jlfs_entry(crc16(cfg_tool), 0x120 + APP_SLOT, len(cfg_tool), 0x82, 0xFF, 0, "cfg_tool.bin"),
        # Region descriptors matching JieLi WL82 layout
        make_jlfs_entry(0xFFFF, 0x93000, 352256, 0x12, 0x80, 0, bytes.fromhex("564d00ffffffffffffffffff00800000")),
        make_jlfs_entry(0xFFFF, 0, FLASH_SIZE, 0x92, 0x82, 0, bytes.fromhex("5052435400ffffffffffffff434f4445")),
        make_jlfs_entry(0xFFFF, 0xE9000, 0x1000, 0x92, 0x80, 0, bytes.fromhex("4254494600ffffffffffffff4155544f")),
        make_jlfs_entry(0xFFFF, 0xEA000, 0x12000, 0x92, 0x81, 1, "USR"),
    ])
    area[32 : 32 + len(entries)] = entries
    area[0:32] = make_jlfs_entry(crc16(area[32:blk]), ENTRY_XIP, blk, 0x83, 0xFF, 0, "app_area_head")

    # Nested cfg directory after app_area_head block
    eq_entry = make_jlfs_entry(crc16(eq), 0x40, len(eq), 0x82, 0xFF, 1, "eq_cfg_hw.bin")
    cfg_body = eq_entry + eq
    cfg_dir = make_jlfs_entry(crc16(cfg_body), 0x20, 0x20 + len(cfg_body), 0x83, 0xFF, 1, "cfg") + cfg_body

    region = bytearray(area + cfg_dir)
    if APP_BASE + len(region) > FLASH_SIZE:
        raise SystemExit(
            f"App region + cfg overflows FLASH_SIZE (0x{APP_BASE + len(region):x} > 0x{FLASH_SIZE:x})"
        )
    sfc_inplace(region, 0, len(region), 0, chip_key)
    flash[APP_BASE : APP_BASE + len(region)] = region

    # Self-verify SFC descramble of app_area_head entry
    check = bytearray(flash[APP_BASE : APP_BASE + 32])
    sfc_inplace(check, 0, 32, 0, chip_key)
    if crc16(check[2:32]) != struct.unpack_from("<H", check, 0)[0]:
        raise SystemExit("Internal error: app_area_head CRC16 check failed after SFC")

    return bytes(flash)


def build_fwsc(flash: bytes, ota: bytes | None, product: str) -> bytes:
    if not (1 <= len(product) <= FWSC_BLOCKS):
        raise SystemExit(f"Invalid product identity length: {product!r} (max {FWSC_BLOCKS} chars)")
    if "_" not in product or not product.rsplit("_", 1)[1].isdigit():
        raise SystemExit(f"Product identity must look like MODEL_NNN (e.g. FM-1_900), got {product!r}")
    if any(((ord(c) + i + 1) & 0xFF) == 0x7D for i, c in enumerate(product)):
        raise SystemExit(f"Product identity {product!r} encodes a character to reserved marker 0x7D")

    files = [(0, "flash.bin", flash)]
    if ota is not None:
        files.append((100, "ota.bin", ota))
    off = 0x400
    ents = []
    for i, (typ, name, data) in enumerate(files):
        off = (off + 0xFF) & ~0xFF
        e = bytearray(0x50)
        struct.pack_into("<HHHHIII", e, 0, typ, i, crc16(data), 0, off, len(data), (len(data) + 31) & ~31)
        nb = name.encode("ascii")
        e[0x40 : 0x40 + len(nb)] = nb
        ents.append((e, off, data))
        off += len(data)
    total = off

    lst = bytearray()
    for e, _, _ in ents:
        x = bytearray(e)
        enc_inplace(x, 0, 0x50)
        lst += x

    hdr = bytearray(0x40)
    struct.pack_into("<IH", hdr, 4, total, len(files))
    struct.pack_into("<HHH", hdr, 10, 0x0004, 0x0200, 0)
    hdr[16 : 16 + len(UFW_CHIP)] = UFW_CHIP
    struct.pack_into("<H", hdr, 2, crc16(lst))
    struct.pack_into("<H", hdr, 0, crc16(hdr[2:0x40]))
    enc_inplace(hdr, 0, 0x40)

    logical = bytearray(b"\xFF" * total)
    logical[0:0x40] = hdr
    logical[0x40 : 0x40 + len(lst)] = lst
    for _, o, data in ents:
        logical[o : o + len(data)] = data

    # Interleave 20 product marker bytes across first 20 * 0x2F logical bytes
    raw = bytearray()
    for i in range(FWSC_BLOCKS):
        ch = product[i] if i < len(product) else None
        marker = ((ord(ch) + i + 1) & 0xFF) if ch is not None else 0x7D
        raw += logical[i * FWSC_KEEP : (i + 1) * FWSC_KEEP] + bytes([marker])
    raw += logical[FWSC_BLOCKS * FWSC_KEEP :]

    # Round-trip self-verification
    stripped = bytearray()
    decoded_id = []
    for i in range(FWSC_BLOCKS):
        blk = raw[i * FWSC_BLOCK : (i + 1) * FWSC_BLOCK]
        stripped += blk[:FWSC_KEEP]
        m = blk[FWSC_KEEP]
        if m != 0x7D:
            decoded_id.append(chr((m - i - 1) & 0xFF))
    stripped += raw[FWSC_BLOCKS * FWSC_BLOCK :]
    assert "".join(decoded_id) == product, "Product marker round-trip failed"
    assert bytes(stripped) == bytes(logical), "Logical image round-trip failed"

    v_hdr = bytearray(stripped[:0x40])
    enc_inplace(v_hdr, 0, 0x40)
    assert crc16(v_hdr[2:0x40]) == struct.unpack_from("<H", v_hdr, 0)[0]
    assert crc16(stripped[0x40 : 0x40 + 0x50 * len(files)]) == struct.unpack_from("<H", v_hdr, 2)[0]
    return bytes(raw)


def main() -> int:
    ap = argparse.ArgumentParser(description="Build an M-VAVE FM-1 .fwsc package (M-Flasher compatible)")
    ap.add_argument("--app-bin", required=True, type=pathlib.Path, help="fulla_fm1_dub_app.bin")
    ap.add_argument("--ota-bin", type=pathlib.Path, default=None, help="Optional RAM update loader ota.bin (<= 19456 B payload) for WebMIDI/M-UPGRADE OTA")
    ap.add_argument("--out", required=True, type=pathlib.Path, help="Output .fwsc path")
    ap.add_argument("--product", default=DEFAULT_PRODUCT, help=f"Identity string (default: {DEFAULT_PRODUCT})")
    ap.add_argument("--key", type=lambda s: int(s, 0), default=DEFAULT_CHIP_KEY, help=f"Chip key (default: 0x{DEFAULT_CHIP_KEY:04X})")
    ap.add_argument(
        "--sdk",
        type=pathlib.Path,
        default=pathlib.Path(os.environ.get("AC79_SDK", os.path.expanduser("~/jieli/fw-AC79_AIoT_SDK"))),
        help="Path to fw-AC79_AIoT_SDK",
    )
    ap.add_argument("--allow-oversize-ota", action="store_true", help="Skip 19456 B stock staging limit check")
    args = ap.parse_args()

    app = args.app_bin.read_bytes()
    ota = args.ota_bin.read_bytes() if args.ota_bin else None

    print(f"Packaging {args.out} (product={args.product}, chip_key=0x{args.key:04X})...")
    if ota is not None:
        verify_ota_bin(ota, args.allow_oversize_ota)
    else:
        print("  ota.bin      : omitted (M-Flasher FLASH FIRMWARE mode)")
    flash = build_flash_bin(app, args.sdk, args.key)
    fwsc = build_fwsc(flash, ota, args.product)

    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_bytes(fwsc)
    print(f"OK! Wrote {args.out} ({len(fwsc)} bytes, {len(fwsc) - FWSC_BLOCKS} logical bytes)")
    print(f"  app.bin      : {len(app)} B / {APP_SLOT} B slot")
    print(f"  flash.bin    : {len(flash)} B (M-Flasher writes 0x04000-0x92FFF only; boot area untouched)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
