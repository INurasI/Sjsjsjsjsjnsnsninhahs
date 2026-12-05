#!/usr/bin/env python3
"""Checks the disc image reader against a synthetic image.

The real thing - the user's disc - is not in the repository and cannot be
downloaded from the sandbox, so the reader is exercised against an image built
here: the same layout the runtime mounts (the magic at sector 32, a root
directory table, a file in it).

Usage: scripts/tests/test_inspect_xdvdfs.py
"""
import hashlib
import os
import struct
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
INSPECT = os.path.join(ROOT, "scripts", "inspect_xdvdfs.py")

SECTOR = 2048
NAME = "default.xex"
PAYLOAD = b"mini ninjas" * 7


def build_image(path):
    """An image with one file, laid out the way the runtime expects."""
    image = bytearray(64 * SECTOR)
    struct.pack_into("20s", image, 32 * SECTOR, b"MICROSOFT*XBOX*MEDIA")
    root_sector = 40
    file_sector = 50
    struct.pack_into("<I", image, 32 * SECTOR + 20, root_sector)
    struct.pack_into("<I", image, 32 * SECTOR + 24, 16)
    base = root_sector * SECTOR
    struct.pack_into("<HH", image, base + 0, 0, 0)
    struct.pack_into("<II", image, base + 4, file_sector, len(PAYLOAD))
    image[base + 12] = 0x00  # a file, not a directory
    image[base + 13] = len(NAME)
    image[base + 14:base + 14 + len(NAME)] = NAME.encode()
    image[file_sector * SECTOR:file_sector * SECTOR + len(PAYLOAD)] = PAYLOAD
    with open(path, "wb") as handle:
        handle.write(bytes(image))
    return PAYLOAD


def run(args):
    return subprocess.run(
        [sys.executable, INSPECT] + args, capture_output=True, text=True
    )


def main():
    failures = []
    with tempfile.TemporaryDirectory() as work:
        image = os.path.join(work, "fake.iso")
        payload = build_image(image)

        listed = run([image])
        if listed.returncode != 0:
            failures.append(f"listing failed: {listed.stderr.strip()}")
        elif NAME not in listed.stdout:
            failures.append(f"the file is missing from the listing:\n{listed.stdout}")
        elif "1 files" not in listed.stdout:
            failures.append(f"the file count is wrong:\n{listed.stdout}")

        hashed = run([image, "--hash", NAME])
        digest = hashlib.sha256(payload).hexdigest()
        if hashed.returncode != 0:
            failures.append(f"hashing failed: {hashed.stderr.strip()}")
        elif digest not in hashed.stdout:
            failures.append(f"the hash is wrong:\n{hashed.stdout}")

        missing = run([image, "--hash", "other.xex"])
        if missing.returncode == 0:
            failures.append("a file that is not in the image was accepted")

        junk = os.path.join(work, "junk.bin")
        with open(junk, "wb") as handle:
            handle.write(b"\x00" * 4096)
        rejected = run([junk])
        if rejected.returncode == 0:
            failures.append("a file that is not a disc image was accepted")

    for failure in failures:
        print(f"FAIL {failure}")
    if failures:
        return 1
    print("the disc image reader lists and hashes what it should")
    return 0


if __name__ == "__main__":
    sys.exit(main())
