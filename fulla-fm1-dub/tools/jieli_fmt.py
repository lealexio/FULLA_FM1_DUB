#!/usr/bin/env python3
"""
Shared JieLi AC7911B / WL82 binary format helpers:
- CRC16 (XMODEM / CCITT-FALSE, poly 0x1021, init 0)
- 16-bit LFSR stream scrambling (enc_inplace) and 32-byte SFC scrambling
- 32-byte JLFS directory/file entry encoder
"""

import struct

APP_BASE = 0x4000


def _make_crc_table() -> tuple:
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


def sfc_transform(data: bytes, start_addr: int, chip_key: int, base: int = APP_BASE) -> bytes:
    if len(data) % 32 != 0:
        raise ValueError("SFC region length must be a multiple of 32 bytes")
    buf = bytearray(data)
    for off in range(0, len(buf), 32):
        addr = start_addr + off
        enc_inplace(buf, off, 32, chip_key ^ ((addr - base) >> 2))
    return bytes(buf)


def make_jlfs_entry(
    dcrc: int,
    offset: int,
    size: int,
    flags: int,
    resvd: int,
    index: int,
    name,
    fill: int = 0xFF,
) -> bytes:
    if isinstance(name, (bytes, bytearray)):
        nm = bytes(name)
        if len(nm) != 16:
            raise ValueError(f"Raw JLFS entry name must be 16 bytes, got {len(nm)}")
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


def _self_test() -> None:
    # Known CRC16-XMODEM test vector
    assert crc16(b"123456789") == 0x31C3, f"Unexpected CRC16: {crc16(b'123456789'):#x}"

    # enc_inplace involution
    orig = bytes(range(64))
    buf = bytearray(orig)
    enc_inplace(buf, 0, len(buf), 0x980F)
    assert bytes(buf) != orig
    enc_inplace(buf, 0, len(buf), 0x980F)
    assert bytes(buf) == orig

    # SFC transform / inplace equivalence and round-trip
    scr_a = sfc_transform(orig, APP_BASE, 0x980F)
    scr_b = bytearray(orig)
    sfc_inplace(scr_b, 0, len(scr_b), 0, 0x980F)
    assert scr_a == bytes(scr_b)
    assert sfc_transform(scr_a, APP_BASE, 0x980F) == orig

    # JLFS entry header length & CRC check
    ent = make_jlfs_entry(0x1234, 0x120, 0x400, 0x82, 0xFF, 0, "app.bin")
    assert len(ent) == 32
    assert struct.unpack_from("<H", ent, 0)[0] == crc16(ent[2:])
    print("jieli_fmt self-tests PASSED")


if __name__ == "__main__":
    _self_test()
