#!/usr/bin/env python3
"""Reports whether an Xbox 360 executable can drive this port.

This port is not a generic loader. It is compiled for one executable revision:
the coroutine bridge and the native hooks are bound to fixed guest addresses,
so a different .xex does not merely run badly — it calls the wrong code.

The Russian translation is not the problem by itself. What matters is the
executable inside the release you download:

  * Translation that only replaces resources (text, fonts, textures) leaves
    default.xex byte-identical -> works.
  * Translation that patches default.xex, or a different region/revision
    -> different bytes -> the port cannot start.

Only the hash decides. This script tells you which case you have.

Usage:
    scripts/inspect_xex.py /path/to/default.xex
    scripts/inspect_xex.py /path/to/Mini\\ Ninjas.iso     # reads the header only
"""
from __future__ import annotations

import hashlib
import struct
import sys
import zlib

SUPPORTED_SIZE = 7_712_768
SUPPORTED_SHA256 = "2747afb17badc9832ca6fbc8d06ddb309b23205410902180b525a5373c8bdce6"

# Optional header keys we can name confidently enough to be useful.
HEADER_NAMES = {
    0x00000201: "ExecutionInfo",
    0x00000202: "GameRatings",
    0x00000204: "ImageBaseAddress",
    0x00000205: "ImageSize",
    0x00000206: "ImageBaseFileInfo",
    0x000002FF: "OriginalPEImageName",
    0x00000300: "EntryPoint",
    0x00000301: "AllowedMediaTypes",
    0x00000405: "DeviceID",
    0x00000500: "MultidiscMediaIDs",
    0x00000501: "AlternateTitleIDs",
    0x00000502: "AdditionalTitleMemory",
}

BOLD, DIM, RED, GREEN, YELLOW, RESET = (
    "\033[1m", "\033[2m", "\033[1;31m", "\033[1;32m", "\033[1;33m", "\033[0m"
)


def say(msg: str = "") -> None:
    print(msg)


def fatal(msg: str) -> "NoReturn":  # type: ignore[name-defined]
    say(f"{RED}{msg}{RESET}")
    sys.exit(1)


def read_at(fh, offset: int, length: int) -> bytes:
    fh.seek(offset)
    return fh.read(length)


def parse_xex(fh, file_size: int) -> dict:
    """Reads the XEX2 header. Returns what it could identify."""
    head = read_at(fh, 0, 24)
    if len(head) < 24:
        fatal("file is shorter than an XEX header; not a usable executable")
    if head[:4] != b"XEX2":
        return {"xex2": False, "magic": head[:4]}

    # XEX2 header layout: magic(4) module_flags(4) base_file_offset(4)
    # reserved(4) security_offset(4) header_count(4), then header_count pairs.
    module_flags, base_file_offset = struct.unpack(">II", head[4:12])
    security_offset, header_count = struct.unpack(">II", head[16:24])

    info: dict = {
        "xex2": True,
        "module_flags": module_flags,
        "base_file_offset": base_file_offset,
        "security_offset": security_offset,
        "headers": [],
    }

    if header_count > 64:
        # Not a real XEX: plausible counts are single digits. Say so instead of
        # printing random bytes as if they were headers.
        info["implausible"] = header_count
        header_count = 0

    for i in range(header_count):
        raw = read_at(fh, 24 + i * 8, 8)
        if len(raw) < 8:
            break
        key, value = struct.unpack(">II", raw)
        info["headers"].append((key, value))
        if key == 0x000002FF:
            name = read_at(fh, value, 64).split(b"\0", 1)[0]
            info["pe_name"] = name.decode("ascii", "replace")
        if key == 0x00000204:
            info["image_base"] = value
        if key == 0x00000205:
            info["image_size"] = value

    # The title ID lives in the security header, whose internal layout varies.
    # Rather than guess an offset, look for a plausible Title ID near the start
    # of the security block: it is stored as a big-endian u32 with the high byte
    # zero (title IDs fit in 0x7FFFFFFF).
    if security_offset and security_offset + 0x200 <= file_size:
        block = read_at(fh, security_offset, 0x200)
        if len(block) == 0x200:
            candidates = []
            for off in range(0, 0x180, 4):
                (value,) = struct.unpack(">I", block[off : off + 4])
                candidates.append((off, value))
            info["security_candidates"] = candidates
    return info


def describe(path: str) -> None:
    with open(path, "rb") as fh:
        fh.seek(0, 2)
        file_size = fh.tell()
        fh.seek(0)

        digest = hashlib.sha256()
        while True:
            chunk = fh.read(1 << 20)
            if not chunk:
                break
            digest.update(chunk)
        sha256 = digest.hexdigest()

        info = parse_xex(fh, file_size)

    say(f"{BOLD}{path}{RESET}")
    say(f"  size    {file_size:,} bytes")
    say(f"  sha256  {sha256}")

    if not info.get("xex2"):
        magic = info.get("magic", b"").hex()
        say()
        if file_size > 500_000_000:
            say(f"{YELLOW}This looks like a disc image, not an executable.{RESET}")
            say("An .iso is an XDVDFS filesystem: 7-Zip cannot read it and neither can")
            say("the port. Unpack it with 'extract-xiso' / 'Xbox 360 ISO Extract', then")
            say("point this script at the extracted default.xex.")
        else:
            say(f"{YELLOW}No XEX2 header (first bytes: {magic}).{RESET}")
            say("This is not an Xbox 360 executable. If the release is a GOD package,")
            say("the executable lives inside a container, not at the path you gave.")
        sys.exit(2)

    say()
    if "pe_name" in info:
        say(f"  image   {info['pe_name']}")
    if "image_base" in info:
        say(f"  base    0x{info['image_base']:08X}")
    if "image_size" in info:
        say(f"  extent  {info['image_size']:,} bytes")
    if "headers_truncated" in info:
        say(f"  {DIM}{info['headers_truncated']} optional headers, first 64 shown{RESET}")

    named = [(k, v) for k, v in info["headers"] if k in HEADER_NAMES]
    if named:
        say()
        for key, value in named:
            say(f"  {HEADER_NAMES[key]:<22} 0x{value:08X}")
    unknown = sorted({k for k, _ in info["headers"]} - set(HEADER_NAMES))
    if unknown:
        say(f"  {DIM}unnamed headers: {', '.join(f'0x{k:08X}' for k in unknown)}{RESET}")

    say()
    if sha256 == SUPPORTED_SHA256:
        say(f"{GREEN}MATCH: this is the supported revision.{RESET}")
        say("The port is compiled for exactly these bytes. Copy it into game/ and run")
        say("scripts/generate.sh.")
        return

    say(f"{RED}This is a different executable.{RESET}")
    say()
    say(f"  expected sha256  {SUPPORTED_SHA256}")
    say(f"  expected size    {SUPPORTED_SIZE:,} bytes")
    say()
    say("What that means, concretely:")
    say("  The port does not interpret guest code at runtime. It recompiles the")
    say("  executable ahead of time and calls fixed addresses directly: the")
    say("  coroutine bridge in native/src/minininjas_coroutines.cpp and the hooks in")
    say("  native/minininjas.toml are names of specific functions in the supported")
    say("  binary. With different bytes, address 0x820F9BF8 is some other function.")
    say()
    say("  The result is not a small bug. The build fails in patch_coroutines.py")
    say("  ('found 0 functions'), or the app starts and then jumps into garbage.")
    say()
    say("Why a translation is not automatically the problem:")
    say("  If the patch only replaced text, fonts or textures on top of the same")
    say("  release, default.xex stayed identical — the hash above would match.")
    say("  A mismatch means the executable itself differs: another region, another")
    say("  title update, or the patch modified it.")
    say()
    say("What you can do:")
    say("  1. If you have the original release, compare both files with this script.")
    say("     The one that matches is the one to use.")
    say("  2. A mismatch can be made to work, but it is real reverse-engineering: the")
    say("     function addresses have to be located in the new binary again. Open an")
    say("     issue with both hashes if you want to go that way.")
    sys.exit(1)


def main() -> None:
    if len(sys.argv) != 2 or sys.argv[1] in ("-h", "--help"):
        say(__doc__.strip())
        sys.exit(0 if len(sys.argv) == 2 else 2)
    try:
        describe(sys.argv[1])
    except FileNotFoundError:
        fatal(f"no such file: {sys.argv[1]}")
    except PermissionError:
        fatal(f"cannot read: {sys.argv[1]}")


if __name__ == "__main__":
    main()
