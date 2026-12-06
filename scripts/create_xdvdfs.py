#!/usr/bin/env python3
"""Builds an Xbox 360 disc image (XDVDFS / GDFX) out of an unpacked game tree.

The runtime mounts a disc image in place of a folder
(sdk/src/filesystem/devices/disc_image_device.cpp), so a game that reaches us
as a folder can be turned into the image the console would have read. This
writes the layout extract-xiso writes: the volume descriptor in sector 32, the
root directory as a binary tree of 14-byte entries, files on their own
sectors. Every reader that understands a retail disc understands the result,
and scripts/inspect_xdvdfs.py can list it.

The result is a reconstruction, not a dump of a retail disc. The bytes on a
retail DVD come from the mastering plant; this image is rebuilt from an
extracted tree. It plays the same and it is not the same file, so it is named
and described as a reconstruction wherever it shows up.

Usage:
  scripts/create_xdvdfs.py Fpl/ "Mini Ninjas (reconstructed).iso"
  scripts/create_xdvdfs.py Fpl/ out.iso --exclude '$SystemUpdate'
"""
import argparse
import hashlib
import os
import struct
import sys
import time
from pathlib import Path

SECTOR = 2048
MAGIC = b"MICROSOFT*XBOX*MEDIA"

# The volume descriptor lives in sector 32 of the game partition. A standalone
# image starts there, so its offset in the file is 32 * 2048.
DESCRIPTOR_SECTOR = 32
DESCRIPTOR_OFFSET = DESCRIPTOR_SECTOR * SECTOR

# Where extract-xiso puts the root directory: sector 0x108, past the space
# a retail disc reserves for the video partition.
ROOT_SECTOR = 0x108

# Images are padded to a whole number of 64 KiB blocks.
FILE_MODULUS = 0x10000

PAD_BYTE = 0xFF

# Entry attributes. A reader only looks at the directory bit; the rest follow
# what a retail disc carries.
ATTR_DIRECTORY = 0x10
ATTR_ARCHIVE = 0x20

# Every entry is a 14-byte header plus its name.
ENTRY_HEADER = 14
MAX_NAME = 255

# The ordinal of a child is its offset in the directory divided by four.
ORDINAL_SIZE = 4

# Windows FILETIME counts 100-nanosecond ticks from 1601-01-01.
FILETIME_EPOCH = 116444736000000000


class LayoutError(Exception):
    """The tree cannot be written as a disc image."""


class Node:
    """One file or directory of the tree being written."""

    __slots__ = (
        "name",
        "source",
        "is_dir",
        "size",
        "children",
        "tree",
        "left",
        "right",
        "entry_offset",
        "start_sector",
        "content_size",
    )

    def __init__(self, name, source, is_dir, size=0):
        self.name = name
        self.source = source
        self.is_dir = is_dir
        self.size = size
        self.children = []
        self.tree = None
        self.left = None
        self.right = None
        self.entry_offset = 0
        self.start_sector = 0
        self.content_size = 0


def sort_key(name):
    """The order the disc keeps its directory entries in.

    XDVDFS compares names as ASCII and ignores case: 'a'..'z' fold onto
    'A'..'Z', every other byte keeps its value, and a byte counts as signed,
    so 0x80..0xFF sort before the letters. extract-xiso compares the same
    way, so a directory written here is searched exactly like one it wrote.
    """
    return tuple(
        b - 32 if 0x61 <= b <= 0x7A else (b - 256 if b >= 0x80 else b)
        for b in name
    )


def sectors(size):
    """How many sectors a run of bytes needs."""
    return (size + SECTOR - 1) // SECTOR


def round_up(size, boundary):
    return (size + boundary - 1) // boundary * boundary


def build_tree(node):
    """Turns a directory's children into the binary tree a disc stores.

    A disc directory is a binary search tree, not a list: every entry points
    at its left and right neighbour and a reader walks those pointers. The
    tree has to stay sorted, and it has to stay shallow, or a lookup turns
    into a walk down one side.

    The middle of the sorted run becomes the root, so the tree is as balanced
    as the names allow. The middle of a run of two or more is never the first
    name, which matters: extract-xiso's reader applies a fix-up for discs
    whose right pointers cross a sector, and it only applies that fix-up
    while it has not seen a left child yet.
    """
    if not node.children:
        node.tree = None
        return
    items = sorted(node.children, key=lambda child: sort_key(child.name))
    for previous, current in zip(items, items[1:]):
        if sort_key(previous.name) == sort_key(current.name):
            raise LayoutError(
                f"{node.source}: '{previous.name.decode('utf-8', 'replace')}' and "
                f"'{current.name.decode('utf-8', 'replace')}' are the same name "
                "on a case-insensitive disc"
            )
    node.children = items
    node.tree = _split(items, 0, len(items))


def _split(items, low, high):
    """The root of the subtree holding items[low:high]."""
    if low >= high:
        return None
    middle = (low + high) // 2
    node = items[middle]
    node.left = _split(items, low, middle)
    node.right = _split(items, middle + 1, high)
    return node


def preorder(node):
    """The order a disc is walked in: the entry, then left, then right."""
    if node is None:
        return
    yield node
    yield from preorder(node.left)
    yield from preorder(node.right)


def layout(root):
    """Places every entry: its offset in its directory and its sectors.

    Returns the first sector that is still free.
    """
    return _layout(root, ROOT_SECTOR)


def _layout(node, current_sector):
    if not node.children:
        # An empty directory is one sector of padding. That is how a reader
        # tells "nothing here" from "one entry": the first two bytes of an
        # empty directory are 0xFFFF, of an entry without children 0x0000.
        node.content_size = SECTOR
        node.start_sector = current_sector
        return current_sector + 1

    # Where each entry sits inside the directory. An entry never crosses a
    # sector: a reader that walks the tree may land on it from any sector,
    # so one that straddled two would be half in each.
    total = 0
    for child in preorder(node.tree):
        length = ENTRY_HEADER + len(child.name)
        length += (-length) % ORDINAL_SIZE
        if sectors(total + length) > sectors(total):
            total += (-total) % SECTOR
        child.entry_offset = total
        total += length
    node.content_size = total
    node.start_sector = current_sector
    current_sector += sectors(total)

    # The files of this directory come first, then its subdirectories.
    for child in preorder(node.tree):
        if not child.is_dir:
            child.start_sector = current_sector
            current_sector += sectors(child.size)
    for child in preorder(node.tree):
        if child.is_dir:
            current_sector = _layout(child, current_sector)
    return current_sector


def ordinal(child):
    """The ordinal a parent stores for a child: 0 means no child."""
    if child is None:
        return 0
    return child.entry_offset // ORDINAL_SIZE


def entry_size(child):
    """The size a parent stores for a child."""
    if child.is_dir:
        return round_up(child.content_size, SECTOR)
    return child.size


def directory_bytes(directory):
    """The bytes of one directory's table."""
    area = bytearray(b"\xff" * (sectors(directory.content_size) * SECTOR))
    for child in preorder(directory.tree):
        left = ordinal(child.left)
        right = ordinal(child.right)
        if left > 0xFFFF or right > 0xFFFF:
            raise LayoutError(
                f"{directory.source}: the directory is too large to address"
            )
        header = struct.pack(
            "<HHIIBB",
            left,
            right,
            child.start_sector,
            entry_size(child),
            ATTR_DIRECTORY if child.is_dir else ATTR_ARCHIVE,
            len(child.name),
        )
        entry = header + child.name
        area[child.entry_offset:child.entry_offset + len(entry)] = entry
    return bytes(area)


def filetime():
    """The time the volume was made, as a Windows FILETIME.

    The time is the only part of the image that is not decided by the tree,
    so it can be pinned: SOURCE_DATE_EPOCH (the usual name for this) turns
    the image into a byte-for-byte repeat of the same tree.
    """
    stamp = os.environ.get("SOURCE_DATE_EPOCH")
    seconds = float(stamp) if stamp else time.time()
    return int(seconds * 10000000) + FILETIME_EPOCH


def descriptor_bytes(root):
    """The volume descriptor: sector 32 of the game partition."""
    header = bytearray()
    header += MAGIC
    header += struct.pack("<I", root.start_sector)
    header += struct.pack("<I", root.content_size)
    header += struct.pack("<Q", filetime())
    header += b"\x00" * 0x7C8
    header += MAGIC
    if len(header) != SECTOR:
        raise LayoutError("the volume descriptor is not one sector long")
    return bytes(header)


def walk(node, prefix=b""):
    """Every node of the tree, parents before children, with its path."""
    path = prefix + b"/" + node.name if prefix else node.name
    yield node, path
    for child in node.children:
        yield from walk(child, path)


def copy_file(node, out):
    """Copies a file's contents, padded to its sector."""
    with open(node.source, "rb") as handle:
        remaining = node.size
        while remaining > 0:
            chunk = handle.read(min(remaining, 1 << 20))
            if not chunk:
                raise LayoutError(f"{node.source} is shorter than expected")
            out.write(chunk)
            remaining -= len(chunk)
    padding = (-node.size) % SECTOR
    if padding:
        out.write(bytes([PAD_BYTE]) * padding)


def write_image(root, destination):
    """Writes the tree as a disc image."""
    end = DESCRIPTOR_OFFSET + SECTOR
    with open(destination, "wb") as out:
        # Sectors 0 to 31 are empty; a retail disc keeps the video partition
        # there, and a standalone image simply leaves the space zeroed.
        out.write(b"\x00" * DESCRIPTOR_OFFSET)
        out.write(descriptor_bytes(root))
        end = max(end, out.tell())

        for node, _ in walk(root):
            if not node.is_dir:
                continue
            position = node.start_sector * SECTOR
            out.seek(position)
            out.write(directory_bytes(node))
            end = max(end, position + sectors(node.content_size) * SECTOR)

        for node, _ in walk(root):
            if node.is_dir:
                continue
            position = node.start_sector * SECTOR
            out.seek(position)
            copy_file(node, out)
            end = max(end, position + sectors(node.size) * SECTOR)

        out.seek(end)
        out.write(b"\x00" * ((FILE_MODULUS - end % FILE_MODULUS) % FILE_MODULUS))
        return out.tell()


def verify(root, destination):
    """Reads the image back and checks it holds the tree that was written."""
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    from inspect_xdvdfs import Image, NotADiscImage  # noqa: E402

    try:
        image = Image(str(destination))
    except NotADiscImage as error:
        raise LayoutError(f"the image that was just written does not read back: {error}")

    expected = {}
    for node, path in walk(root):
        if node.is_dir:
            continue
        expected[path] = node.size
    found = {path.encode("utf-8"): size for path, size, _ in image.list_entries()}
    if found != expected:
        missing = sorted(set(expected) - set(found))
        extra = sorted(set(found) - set(expected))
        raise LayoutError(
            "the image that was just written does not hold the tree: "
            f"missing {missing[:4]}, unexpected {extra[:4]}"
        )


def excluded(path, names):
    """Whether an entry is excluded by name."""
    return os.path.basename(path) in names


def collect(source, excludes):
    """Scans the tree, dropping the excluded names."""
    root = Node(b"", source, True)
    pending = [(source, root)]
    while pending:
        directory, node = pending.pop()
        entries = []
        for entry in os.scandir(directory):
            if entry.name in (".", ".."):
                continue
            if excludes and excluded(entry.path, excludes):
                continue
            entries.append(entry)
        entries.sort(key=lambda entry: sort_key(os.fsencode(entry.name)))
        for entry in entries:
            name = os.fsencode(entry.name)
            if len(name) > MAX_NAME:
                raise LayoutError(
                    f"{entry.path}: the name is {len(name)} bytes, "
                    f"a disc entry holds at most {MAX_NAME}"
                )
            if entry.is_dir(follow_symlinks=False):
                child = Node(name, Path(entry.path), True)
                node.children.append(child)
                pending.append((Path(entry.path), child))
            elif entry.is_file(follow_symlinks=True):
                node.children.append(
                    Node(name, Path(entry.path), False, entry.stat().st_size)
                )
    return root


def sha256_of(path):
    digest = hashlib.sha256()
    with open(path, "rb") as handle:
        for chunk in iter(lambda: handle.read(1 << 20), b""):
            digest.update(chunk)
    return digest.hexdigest()


def main():
    parser = argparse.ArgumentParser(
        description="Build an Xbox 360 disc image (XDVDFS) from an unpacked tree.",
        epilog=(
            "The image is a reconstruction: it is rebuilt from an extracted "
            "tree, not dumped from a retail disc."
        ),
    )
    parser.add_argument("source", help="the directory holding the game tree")
    parser.add_argument("output", help="the .iso file to write")
    parser.add_argument(
        "--exclude",
        action="append",
        default=[],
        metavar="NAME",
        help="skip entries with this name, at any depth (repeatable)",
    )
    parser.add_argument(
        "--force",
        action="store_true",
        help="overwrite the output file if it is already there",
    )
    parser.add_argument(
        "--no-verify",
        action="store_true",
        help="do not read the image back after writing it",
    )
    parser.add_argument("--quiet", action="store_true", help="print nothing but errors")
    args = parser.parse_args()

    source = Path(args.source)
    if not source.is_dir():
        print(f"error: {source} is not a directory", file=sys.stderr)
        return 2

    output = Path(args.output)
    if output.exists() and not args.force:
        print(
            f"error: {output} is already there; pass --force to overwrite it",
            file=sys.stderr,
        )
        return 2

    try:
        root = collect(source, set(args.exclude))
        if not root.children:
            raise LayoutError(f"{source} is empty")
        for node, _ in walk(root):
            if node.is_dir:
                build_tree(node)
        layout(root)
        size = write_image(root, output)
        if not args.no_verify:
            verify(root, output)
    except LayoutError as error:
        print(f"error: {error}", file=sys.stderr)
        return 1
    except OSError as error:
        print(f"error: {error}", file=sys.stderr)
        return 1

    if not args.quiet:
        files = sum(1 for node, _ in walk(root) if not node.is_dir)
        directories = sum(1 for node, _ in walk(root) if node.is_dir) - 1
        content = sum(node.size for node, _ in walk(root) if not node.is_dir)
        print(f"reconstruction: {source} -> {output}")
        print("  this is a rebuilt image, not a dump of a retail disc")
        print(
            f"  root sector {root.start_sector:#x}, root size {root.content_size} bytes"
        )
        print(
            f"  {files} files, {directories} directories, "
            f"{content} bytes of content"
        )
        print(f"  image size {size} bytes")
        print(f"  sha256 {sha256_of(output)}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
