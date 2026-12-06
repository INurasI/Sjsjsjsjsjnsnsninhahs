#!/usr/bin/env python3
"""Lists what is inside an Xbox 360 disc image (XDVDFS / GDFX).

The runtime mounts such an image in place - the SDK's DiscImageDevice reads
the guest's paths straight out of it - so the image is a complete game, not a
shortcut to one. This tool answers the question the launcher cannot: what is
actually inside the image the user picked?

The parsing mirrors the C++ implementation the runtime uses
(sdk/src/filesystem/devices/disc_image_device.cpp), so what is listed here is
what the game will see.

Usage:
  scripts/inspect_xdvdfs.py "Mini Ninjas.iso"
  scripts/inspect_xdvdfs.py "Mini Ninjas.iso" --hash default.xex
"""
import argparse
import hashlib
import os
import struct
import sys

SECTOR = 2048
MAGIC = b"MICROSOFT*XBOX*MEDIA"

# The game partition does not start at offset 0 in every dump: the runtime
# tries these offsets and uses the first one that carries the magic.
LIKELY_OFFSETS = (
    0x00000000,
    0x0000FB20,
    0x00020600,
    0x02080000,
    0x0FD90000,
    0x18300000,
)

DIRECTORY_ATTRIBUTE = 0x10


class NotADiscImage(Exception):
    pass


class Image:
    """An Xbox 360 disc image, read on demand."""

    def __init__(self, path):
        self.path = path
        self.handle = open(path, "rb")
        self.size = os.path.getsize(path)
        self.files = 0
        self.total_size = 0
        self._locate_volume()

    def _locate_volume(self):
        for game_offset in LIKELY_OFFSETS:
            position = game_offset + 32 * SECTOR
            if position + 28 > self.size:
                continue
            self.handle.seek(position)
            header = self.handle.read(28)
            if header[:20] != MAGIC:
                continue
            root_sector = struct.unpack_from("<I", header, 20)[0]
            root_size = struct.unpack_from("<I", header, 24)[0]
            if not 13 <= root_size <= 32 * 1024 * 1024:
                continue
            self.game_offset = game_offset
            self.root_sector = root_sector
            self.root_size = root_size
            self.root_offset = game_offset + root_sector * SECTOR
            return
        raise NotADiscImage(
            "no MICROSOFT*XBOX*MEDIA magic found: this is not an Xbox 360 disc image"
        )

    def read_at(self, offset, length):
        self.handle.seek(offset)
        return self.handle.read(length)

    def list_entries(self):
        """The image's file tree, as a list of (path, size, offset)."""
        root = self.read_at(self.root_offset, max(SECTOR, self.root_size))
        found = []
        self._read_entry(root, 0, "", found, 0)
        return found

    def _read_entry(self, buffer, ordinal, prefix, found, depth):
        if depth > 64:
            return
        position = ordinal * 4
        if position + 14 > len(buffer):
            return
        node_left, node_right = struct.unpack_from("<HH", buffer, position)

        # An empty directory is one sector of 0xFF, so its first entry reads
        # as two children of 0xFFFF and a name of 255 0xFF bytes. There is
        # nothing inside it: stop here instead of walking into the padding.
        if node_left == 0xFFFF and node_right == 0xFFFF:
            return

        sector, length = struct.unpack_from("<II", buffer, position + 4)
        attributes = buffer[position + 12]
        name_length = buffer[position + 13]
        name = buffer[position + 14:position + 14 + name_length].decode("utf-8", "replace")

        if node_left:
            self._read_entry(buffer, node_left, prefix, found, depth + 1)

        path = prefix + name
        if attributes & DIRECTORY_ATTRIBUTE:
            if length:
                table = self.read_at(
                    self.game_offset + sector * SECTOR,
                    ((length + SECTOR - 1) // SECTOR) * SECTOR,
                )
                self._read_entry(table, 0, path + "/", found, depth + 1)
        else:
            self.files += 1
            self.total_size += length
            found.append((path, length, self.game_offset + sector * SECTOR))

        if node_right:
            self._read_entry(buffer, node_right, prefix, found, depth + 1)

    def hash_of(self, path, offset, size):
        digest = hashlib.sha256()
        remaining = size
        position = offset
        while remaining > 0:
            chunk = self.read_at(position, min(remaining, 1024 * 1024))
            if not chunk:
                break
            digest.update(chunk)
            position += len(chunk)
            remaining -= len(chunk)
        return digest.hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("image", help="the .iso file")
    parser.add_argument(
        "--hash",
        metavar="PATH",
        help="also print the SHA-256 of a file inside the image",
    )
    parser.add_argument(
        "--max-size",
        type=int,
        default=0,
        help="expected size of the hashed file; a mismatch is reported",
    )
    args = parser.parse_args()

    try:
        image = Image(args.image)
    except NotADiscImage as error:
        print("error:", error, file=sys.stderr)
        return 2

    print(f"image: {args.image} ({image.size} bytes)")
    print(
        f"game partition at {image.game_offset:#x}, "
        f"root sector {image.root_sector}, root size {image.root_size}"
    )
    entries = image.list_entries()
    for path, size, _ in sorted(entries):
        print(f"{size:>12}  {path}")
    print(f"{image.files} files, {image.total_size} bytes in total")

    if args.hash:
        for path, size, offset in entries:
            if path.lower() == args.hash.lower():
                digest = image.hash_of(path, offset, size)
                print(f"sha256({path}) = {digest}  ({size} bytes)")
                if args.max_size and size != args.max_size:
                    print(
                        f"error: {path} is {size} bytes, expected {args.max_size}",
                        file=sys.stderr,
                    )
                    return 1
                return 0
        print(f"error: {args.hash} is not in the image", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
