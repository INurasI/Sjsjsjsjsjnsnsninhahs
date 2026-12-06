#!/usr/bin/env python3
"""Checks the disc image writer against a synthetic tree.

The real game is not in the repository, so the writer is exercised against a
tree built here: the same things the real one has, plus the awkward cases -
an empty directory, a name long enough to matter, a file that is a whole
number of sectors, a file of no bytes at all, and a directory with enough
entries to spill into a second sector.

The image that comes out is read back with scripts/inspect_xdvdfs.py, the
reader the runtime mirrors, and with a parser written here that checks the
rules a disc imposes on its own layout.

Usage: scripts/tests/test_create_xdvdfs.py
"""
import hashlib
import os
import struct
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
CREATE = os.path.join(ROOT, "scripts", "create_xdvdfs.py")
INSPECT = os.path.join(ROOT, "scripts", "inspect_xdvdfs.py")

SECTOR = 2048
MAGIC = b"MICROSOFT*XBOX*MEDIA"

# A directory with this many entries cannot fit in one sector, so the writer
# has to start a new one part-way through.
MANY = 90

LONG_NAME = "a" * 200 + ".dat"


def run(args):
    return subprocess.run(
        [sys.executable] + args, capture_output=True, text=True
    )


def build_tree(work):
    """A tree with the shapes the writer has to get right."""
    tree = os.path.join(work, "tree")
    os.makedirs(os.path.join(tree, "scenes", "AllLevels"))
    os.makedirs(os.path.join(tree, "movies"))

    files = {
        "default.xex": b"mini ninjas" * 7,
        "XBox2_Eng.str": b"str",
        # Names whose order depends on the case: a disc sorts them without
        # regard to case, so 'apple' comes before 'Banana' even though the
        # raw bytes say the other way round.
        "apple.txt": b"apple",
        "Banana.txt": b"banana",
        "cherry.txt": b"cherry",
        # A file of no bytes: the entry still has to be there.
        "empty.bin": b"",
        # A file that ends exactly on a sector boundary.
        "whole.bin": b"s" * SECTOR,
        # A file that is not a whole number of sectors.
        "partial.bin": b"p" * (SECTOR + 17),
        "scenes/level1.zip": b"level one",
        "scenes/level2.zip": b"level two",
        "scenes/AllLevels/x.WAV": b"wave",
        LONG_NAME: b"long name",
    }
    for index in range(MANY):
        files[f"scenes/level{index:03d}.zip"] = f"level {index}".encode()

    for name, payload in files.items():
        path = os.path.join(tree, name)
        with open(path, "wb") as handle:
            handle.write(payload)
    return tree, files


def parse_table(image, sector, size):
    """Every entry of a directory table, in the order a search tree gives.

    The entries come out in order, which is the point: a disc directory is a
    search tree, and walking it in order has to give the names sorted.
    """
    count = (size + SECTOR - 1) // SECTOR
    table = image[sector * SECTOR:sector * SECTOR + count * SECTOR]
    entries = []

    def visit(ordinal):
        offset = ordinal * 4
        if offset + 14 > len(table):
            return
        left, right = struct.unpack_from("<HH", table, offset)
        if left == 0xFFFF and right == 0xFFFF:
            return
        entry_sector, length = struct.unpack_from("<II", table, offset + 4)
        attributes = table[offset + 12]
        name_length = table[offset + 13]
        name = table[offset + 14:offset + 14 + name_length]
        if left:
            visit(left)
        entries.append((offset, name, entry_sector, length, attributes))
        if right:
            visit(right)
    visit(0)
    return entries


def fold(name):
    """The order a disc keeps names in: ASCII, case does not matter."""
    return bytes(b - 32 if 0x61 <= b <= 0x7A else b for b in name)


def locate(image, sector, size, path):
    """Where a file of the tree is: its sector and its length."""
    parts = path.split("/")
    table_sector, table_size = sector, size
    for index, part in enumerate(parts):
        for offset, name, entry_sector, length, attributes in parse_table(
            image, table_sector, table_size
        ):
            if name.decode() != part:
                continue
            if index == len(parts) - 1:
                return entry_sector, length
            table_sector, table_size = entry_sector, length
            break
        else:
            raise KeyError(path)
    raise KeyError(path)


def check_tree(image, root_sector, root_size, files, failures):
    """The rules a disc imposes on the tree it holds."""

    def walk(sector, size, where):
        entries = parse_table(image, sector, size)

        # A disc directory is a search tree, so walking it in order gives
        # the names sorted.
        names = [entry[1] for entry in entries]
        if names != sorted(names, key=fold):
            failures.append(f"the entries of {where} are not sorted")

        for offset, name, entry_sector, length, attributes in entries:
            if attributes & 0x10:
                continue
            # An entry never crosses a sector: a reader may reach it from
            # any sector of the table.
            if offset // SECTOR != (offset + 14 + len(name) - 1) // SECTOR:
                failures.append(f"the entry for {name!r} in {where} crosses a sector")

        for offset, name, entry_sector, length, attributes in entries:
            if attributes & 0x10:
                walk(entry_sector, length, where + name.decode() + "/")

    walk(root_sector, root_size, "/")

    for name, payload in files.items():
        sector, length = locate(image, root_sector, root_size, name)
        if length != len(payload):
            failures.append(f"{name} is {length} bytes in the image, expected {len(payload)}")
            continue
        got = hashlib.sha256(image[sector * SECTOR:sector * SECTOR + length]).hexdigest()
        if got != hashlib.sha256(payload).hexdigest():
            failures.append(f"{name} does not hold what it should")


def main():
    failures = []
    with tempfile.TemporaryDirectory() as work:
        tree, files = build_tree(work)
        image = os.path.join(work, "out.iso")

        written = run([CREATE, tree, image])
        if written.returncode != 0:
            failures.append(f"the writer failed: {written.stderr.strip()}")
            print("\n".join(f"FAIL {failure}" for failure in failures))
            return 1

        if not os.path.exists(image):
            failures.append("the writer did not write the image")
            print("\n".join(f"FAIL {failure}" for failure in failures))
            return 1

        with open(image, "rb") as handle:
            data = handle.read()

        # The volume descriptor sits in sector 32, the way a reader looks
        # for it.
        if data[32 * SECTOR:32 * SECTOR + 20] != MAGIC:
            failures.append("the volume descriptor is not in sector 32")
        root_sector = struct.unpack_from("<I", data, 32 * SECTOR + 20)[0]
        root_size = struct.unpack_from("<I", data, 32 * SECTOR + 24)[0]
        if root_sector == 0 or root_size == 0:
            failures.append("the volume descriptor points nowhere")

        if len(data) % 0x10000:
            failures.append("the image is not a whole number of 64 KiB blocks")

        # The reader the runtime mirrors has to see the tree.
        listed = run([INSPECT, image])
        if listed.returncode != 0:
            failures.append(f"the image does not list: {listed.stderr.strip()}")
        else:
            for name, payload in files.items():
                if name not in listed.stdout:
                    failures.append(f"{name} is missing from the listing")
            for line in listed.stdout.splitlines():
                if "files," in line:
                    count = int(line.split()[0])
                    if count != len(files):
                        failures.append(
                            f"the listing holds {count} files, expected {len(files)}"
                        )

        hashed = run([INSPECT, image, "--hash", "default.xex"])
        digest = hashlib.sha256(files["default.xex"]).hexdigest()
        if hashed.returncode != 0 or digest not in hashed.stdout:
            failures.append("the file inside the image does not hash to its source")

        # The empty directory has to stay empty: a reader that walks into it
        # finds nothing, and the writer does not leave a stray file there.
        if "movies/" in listed.stdout:
            failures.append("the empty directory shows up as a file")
        empty = [
            entry
            for entry in parse_table(data, root_sector, root_size)
            if entry[1] == b"movies"
        ]
        if not empty:
            failures.append("the empty directory is not in the image")
        elif not empty[0][4] & 0x10:
            failures.append("the empty directory is not marked as a directory")
        elif parse_table(data, empty[0][2], empty[0][3]):
            failures.append("the empty directory is not empty")

        check_tree(data, root_sector, root_size, files, failures)

        # The writer does not quietly overwrite what is already there.
        again = run([CREATE, tree, image])
        if again.returncode == 0:
            failures.append("the writer overwrote an image without being asked to")
        forced = run([CREATE, tree, image, "--force"])
        if forced.returncode != 0:
            failures.append(f"--force did not work: {forced.stderr.strip()}")

        # Two names that are the same on a disc cannot both be there.
        clash = os.path.join(work, "clash")
        os.makedirs(clash)
        with open(os.path.join(clash, "Level"), "wb") as handle:
            handle.write(b"one")
        with open(os.path.join(clash, "level"), "wb") as handle:
            handle.write(b"two")
        rejected = run([CREATE, clash, os.path.join(work, "clash.iso")])
        if rejected.returncode == 0:
            failures.append("two names that are the same on a disc were accepted")

    for failure in failures:
        print(f"FAIL {failure}")
    if failures:
        return 1
    print("the disc image writer writes a tree that reads back the same")
    return 0


if __name__ == "__main__":
    sys.exit(main())
