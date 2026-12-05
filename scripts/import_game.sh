#!/usr/bin/env bash
# Imports your own Mini Ninjas game data into game/.
#
# Handles the three shapes people actually end up with:
#   1. One archive:      Mini Ninjas.7z, .zip, .rar
#   2. A split archive:  Данные.7z.001 + Данные.7z.002 + ...
#   3. An extracted folder that already contains default.xex
#
# The script stages the contents, finds default.xex, checks its size and
# SHA-256 against the one revision this port is compiled for, and only then
# moves the tree into game/. A wrong or damaged copy leaves game/ untouched.
#
# Usage:
#   scripts/import_game.sh ~/Downloads/"Mini Ninjas.7z"
#   scripts/import_game.sh ~/Downloads/Data.7z.001
#   scripts/import_game.sh ~/Downloads/game/          # already extracted
#   scripts/import_game.sh archive.7z --password secret
#   scripts/import_game.sh archive.7z --dry-run       # inspect only
set -euo pipefail

XEX_NAME=default.xex
XEX_SIZE=7712768
XEX_SHA256=2747afb17badc9832ca6fbc8d06ddb309b23205410902180b525a5373c8bdce6

repo_root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
cd "$repo_root"

log()  { printf '\033[1m[import]\033[0m %s\n' "$*"; }
warn() { printf '\033[1;33m[import]\033[0m %s\n' "$*" >&2; }
die()  { printf '\033[1;31m[import]\033[0m %s\n' "$*" >&2; exit 1; }

source_path=""
password=""
dry_run=0
while [ $# -gt 0 ]; do
  case "$1" in
    --password|-p) password="${2:-}"; shift 2 ;;
    --dry-run|-n)  dry_run=1; shift ;;
    -h|--help)     sed -n '2,20p' "$0"; exit 0 ;;
    -*)            die "unknown option: $1" ;;
    *)             source_path="$1"; shift ;;
  esac
done
[ -n "$source_path" ] || die "usage: scripts/import_game.sh <archive-or-folder> [--password P] [--dry-run]"
[ -e "$source_path" ] || die "no such file or folder: $source_path"

source_path=$(cd -- "$(dirname -- "$source_path")" && pwd)/$(basename -- "$source_path")

stage=build/import-stage
rm -rf "$stage"
mkdir -p "$stage"

# ── Extract ─────────────────────────────────────────────────────────────────
find_7z() {
  for candidate in 7z 7zz 7za 7zr; do
    command -v "$candidate" >/dev/null 2>&1 && { echo "$candidate"; return; }
  done
  # Common Windows install location, reachable from Git Bash / WSL.
  for candidate in "/c/Program Files/7-Zip/7z.exe" "/mnt/c/Program Files/7-Zip/7z.exe"; do
    [ -x "$candidate" ] && { echo "$candidate"; return; }
  done
  return 1
}

extract_7z_with_py7zr() {
  python3 - "$1" "$stage" "$password" <<'PYEOF'
import sys
try:
    import py7zr
except ImportError:
    sys.exit("py7zr is not installed: pip install py7zr")
archive, out, password = sys.argv[1], sys.argv[2], sys.argv[3] or None
try:
    with py7zr.SevenZipFile(archive, mode='r', password=password) as z:
        z.extractall(path=out)
except py7zr.exceptions.Bad7zFile as e:
    sys.exit(f"the archive is damaged or incomplete ({e}).\n"
             "If it is split, make sure every part is in the same folder "
             "and start from the .001 file.")
except py7zr.exceptions.PasswordRequired:
    sys.exit("the archive is password protected: pass --password YOUR_PASSWORD")
except Exception as e:                                    # noqa: BLE001
    sys.exit(f"could not extract: {type(e).__name__}: {e}")
PYEOF
}

# If the selected file is part of a split archive, an archiver has to be given
# the .001 part: it follows the chain from there and stops at the first gap.
# Only the resolved path goes to stdout; messages must go to stderr so they do
# not end up inside $(...).
resolve_multivolume() {
  case "$1" in
    *.7z.0[0-9][0-9]|*.7z.0[0-9][0-9][0-9])
      dir=$(dirname -- "$1")
      stem=$(basename -- "${1%.7z.0*}")
      parts=$(ls -1 "$dir/$stem".7z.[0-9][0-9][0-9] 2>/dev/null | wc -l | tr -d ' ')
      warn "split archive: $parts part(s) in $dir"
      first="$dir/$stem.7z.001"
      [ -f "$first" ] || die "part .001 is missing; extraction starts from it"
      if [ "$(basename -- "$1")" != "$stem.7z.001" ]; then
        warn "opening $stem.7z.001 instead: an archiver reads the chain from the first part"
      fi
      printf '%s\n' "$first"
      return 0 ;;
  esac
  printf '%s\n' "$1"
}

archive=$(resolve_multivolume "$source_path")

if [ -d "$source_path" ]; then
  log "source is a folder: $source_path"
  cp -a "$source_path"/. "$stage"/
else
  case "$archive" in
    *.7z|*.7z.001)
      sevenz=$(find_7z) || true
      if [ -n "${sevenz:-}" ]; then
        log "extracting with $sevenz (this can take a while)"
        args=(x -y "-o$stage")
        [ -n "$password" ] && args+=("-p$password")
        "$sevenz" "${args[@]}" "$archive" >/dev/null || die "extraction failed (wrong password, or a damaged/missing part)"
      else
        # py7zr reads a single .7z only: it does not follow a .001/.002 chain.
        case "$archive" in
          *.001)
            die "this is a split archive and only 7-Zip can join the parts.
Install 7-Zip (https://7-zip.org) and run this again:
  Windows:  \"C:\\Program Files\\7-Zip\\7z.exe\" x <path>\\Data.7z.001
  Linux:    sudo apt install p7zip-full && 7z x <path>/Data.7z.001
  macOS:    brew install sevenzip && 7z x <path>/Data.7z.001
Then point this script at the extracted folder." ;;
        esac
        log "7-Zip not found, falling back to py7zr (single-file archives only)"
        extract_7z_with_py7zr "$archive" || die "could not extract the archive"
      fi ;;
    *.rar)
      sevenz=$(find_7z) || die "RAR needs 7-Zip (or unrar). Install 7-Zip and re-run."
      sevenz_args=(x -y "-o$stage")
      [ -n "$password" ] && sevenz_args+=("-p$password")
      "$sevenz" "${sevenz_args[@]}" "$archive" >/dev/null || die "extraction failed" ;;
    *.zip)
      log "extracting zip"
      if command -v unzip >/dev/null 2>&1; then
        unzip -q -o "$archive" -d "$stage" || die "extraction failed"
      else
        sevenz=$(find_7z) || die "no unzip and no 7-Zip"
        "$sevenz" x -y "-o$stage" "$archive" >/dev/null || die "extraction failed"
      fi ;;
    *)
      die "unsupported file type: $archive
Supported: .7z, .7z.001 (split), .zip, .rar, or a folder." ;;
  esac
fi

# ── Locate default.xex ──────────────────────────────────────────────────────
xex=$(find "$stage" -type f -iname "$XEX_NAME" | head -n 1)
if [ -z "$xex" ]; then
  iso=$(find "$stage" -type f -iname '*.iso' | head -n 1)
  if [ -n "$iso" ]; then
    die "the archive contains a disc image, not an extracted tree:
  $iso
7-Zip cannot read Xbox 360 XDVDFS images. Unpack the ISO first with
'extract-xiso', 'Xbox 360 ISO Extract' or wxPirs, then point this script at the
resulting folder. See docs/IMPORT_GAME.md."
  fi
  warn "extracted contents:"
  (cd "$stage" && find . -maxdepth 2 | head -n 40) >&2
  die "no $XEX_NAME anywhere in the archive"
fi

disc_root=$(dirname -- "$xex")
log "found $XEX_NAME at: ${xex#"$stage"/}"

# ── Verify the revision ─────────────────────────────────────────────────────
size=$(wc -c < "$xex" | tr -d ' ')
if [ "$size" != "$XEX_SIZE" ]; then
  die "$XEX_NAME is $size bytes, expected $XEX_SIZE.
That is a different disc or a truncated copy; this port is compiled for one
specific executable revision (Title ID 534307E4)."
fi

if command -v sha256sum >/dev/null 2>&1; then
  actual=$(sha256sum "$xex" | cut -d' ' -f1)
else
  actual=$(shasum -a 256 "$xex" | cut -d' ' -f1)
fi
if [ "$actual" != "$XEX_SHA256" ]; then
  die "$XEX_NAME has the wrong SHA-256:
  got      $actual
  expected $XEX_SHA256"
fi
log "size and SHA-256 match the supported revision"

# ── What will be installed ──────────────────────────────────────────────────
files=$(find "$disc_root" -type f | wc -l | tr -d ' ')
bytes=$(du -sh "$disc_root" | cut -f1)
log "disc tree: $files files, $bytes"

if command -v git >/dev/null 2>&1 && git check-ignore -q game/ 2>/dev/null; then
  log "game/ is git-ignored, so none of this reaches the repository"
else
  warn "game/ does not look git-ignored; check .gitignore before committing"
fi

if [ "$dry_run" = 1 ]; then
  log "--dry-run: verified, nothing copied"
  log "top-level entries:"
  (cd "$disc_root" && ls -1 | head -n 30)
  exit 0
fi

# ── Install ─────────────────────────────────────────────────────────────────
log "installing into game/"
rm -rf game
mkdir -p game
shopt -s dotglob nullglob
mv "$disc_root"/* game/ 2>/dev/null || true
shopt -u dotglob nullglob

[ -f "game/$XEX_NAME" ] || die "install failed: game/$XEX_NAME is missing"
rm -rf "$stage"

size_total=$(du -sh game | cut -f1)
log "done: $size_total in game/"
log "next: scripts/generate.sh"