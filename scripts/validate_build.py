#!/usr/bin/env python3
"""Fail the build early when the PS4 executable or package manifest is incomplete."""
from __future__ import annotations

import argparse
import struct
import sys
from pathlib import Path

SELF_MAGIC = b"\x4f\x15\x3d\x1d"


def validate_self(path: Path) -> None:
    if not path.is_file():
        raise SystemExit(f"missing PS4 executable: {path}")
    data = path.read_bytes()
    if len(data) < 0x400:
        raise SystemExit(f"eboot.bin is implausibly small: {len(data)} bytes")
    if data[:4] != SELF_MAGIC:
        raise SystemExit(
            f"eboot.bin is not a PS4 SELF (magic={data[:4].hex(' ')})"
        )
    header_size = struct.unpack_from("<H", data, 0x0C)[0]
    meta_size = struct.unpack_from("<H", data, 0x0E)[0]
    declared_size = struct.unpack_from("<Q", data, 0x10)[0]
    segment_count = struct.unpack_from("<H", data, 0x18)[0]
    minimum_header = 0x20 + segment_count * 0x20
    if not segment_count or segment_count > 64:
        raise SystemExit(f"invalid SELF segment count: {segment_count}")
    if header_size < minimum_header or header_size > len(data):
        raise SystemExit(
            f"invalid SELF header size: {header_size:#x} (need >= {minimum_header:#x})"
        )
    if not meta_size or meta_size > header_size:
        raise SystemExit(f"invalid SELF metadata size: {meta_size:#x}")
    if declared_size != len(data):
        raise SystemExit(
            f"SELF length mismatch: header says {declared_size}, file is {len(data)}"
        )
    print(
        f"SELF OK: {path} | {len(data):,} bytes | "
        f"{segment_count} segments | header {header_size:#x}"
    )


def validate_manifest(path: Path) -> None:
    if not path.is_file():
        raise SystemExit(f"missing package manifest: {path}")
    text = path.read_text(encoding="utf-8")
    for required in ("eboot.bin", "sce_sys/param.sfo", "sce_sys/icon0.png"):
        if required not in text:
            raise SystemExit(f"GP4 manifest does not include {required}")
    print("GP4 manifest OK: executable, SFO and icon are included")


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--self", type=Path)
    parser.add_argument("--manifest", type=Path)
    args = parser.parse_args()
    if not args.self and not args.manifest:
        parser.error("provide --self and/or --manifest")
    if args.self:
        validate_self(args.self)
    if args.manifest:
        validate_manifest(args.manifest)


if __name__ == "__main__":
    main()
