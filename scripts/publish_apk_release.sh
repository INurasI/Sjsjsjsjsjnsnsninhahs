#!/usr/bin/env bash
# Publishes an APK into the draft release "apk-latest".
#
# Usage:
#   GH_TOKEN=... GITHUB_REPOSITORY=owner/name \
#     scripts/publish_apk_release.sh path/to/app-release.apk
#
# Why a draft release: the APK contains the recompiled game, which must not
# be published. A draft is listed only for people who have write access to
# the repository, and it never gets a tag.
#
# What this script had to survive, all of it found the hard way:
#   * GitHub serves the asset upload route on uploads.github.com. The same
#     path on api.github.com answers 404, and `gh api --hostname
#     uploads.github.com` asks for api.uploads.github.com, which does not
#     exist - so the upload goes to a full URL, which gh takes as it is.
#   * `gh release upload` looks the release up by tag, and a draft has no
#     tag in git: the release is addressed by its id instead.
#   * A release holds one asset per name, so uploading a second file under a
#     name that is taken is answered with 422 "Validation Failed". The old
#     file is deleted first; if that deletion is refused, the whole draft is
#     recreated and the file goes into the new one.
#   * Any step that fails under `set -e` would die without a word, and the
#     Actions log host is not reachable from the sandbox, so an ERR trap
#     turns every failure into an annotation.
set -uo pipefail

apk=${1:-}
[ -n "$apk" ] || { echo "usage: $0 <apk>" >&2; exit 2; }
[ -f "$apk" ] || { echo "no such file: $apk" >&2; exit 2; }
[ -n "${GH_TOKEN:-}" ] || { echo "GH_TOKEN is not set" >&2; exit 2; }
[ -n "${GITHUB_REPOSITORY:-}" ] || { echo "GITHUB_REPOSITORY is not set" >&2; exit 2; }

tag=${APK_RELEASE_TAG:-apk-latest}
repo=$GITHUB_REPOSITORY
name=$(basename "$apk")
size=$(stat -c %s "$apk")
summary=${GITHUB_STEP_SUMMARY:-/dev/null}

note() { echo "$*" | tee -a "$summary"; }
error() {
  echo "::error title=release::$*"
  echo "release: $*" | tee -a "$summary" >&2
}
# Every unexpected failure becomes an annotation instead of a silent exit.
trap 'rc=$?; error "the script died at line $LINENO (exit $rc): $BASH_COMMAND"' ERR

note "### publishing $name ($size bytes) to the draft release $tag"
note "gh version: $(gh --version 2>/dev/null | head -n 1)"

# ── The release ──────────────────────────────────────────────────────────────
create_release() {
  gh api -X POST "repos/$repo/releases" \
    -f tag_name="$tag" \
    -f name="Mini Ninjas APK (draft)" \
    -f body="The latest playable build. A draft on purpose: the APK contains the recompiled game and must not be published." \
    -F draft=true --jq .id
}

# A draft release has no tag in git, so "get a release by tag" does not find
# it: list the releases and match the tag instead.
id=$(gh api "repos/$repo/releases" --paginate \
      --jq "map(select(.tag_name == \"$tag\")) | .[0].id // empty" 2>/dev/null) || id=""
if [ -z "$id" ]; then
  note "creating the draft release $tag"
  id=$(create_release 2>&1) || { error "creating the release failed: $id"; exit 1; }
fi
[ -n "$id" ] || { error "no release id for $tag"; exit 1; }
note "release id: $id"

# ── The upload ───────────────────────────────────────────────────────────────
# A release holds one asset per name: uploading a second file under a name
# that is already taken is answered with 422 "Validation Failed". The old
# file is deleted before every attempt, so the release always carries the
# newest build and a run that lost the race with another one recovers.
drop_old() {
  local old
  old=$(gh api "repos/$repo/releases/$id/assets" \
          --jq "map(select(.name == \"$name\")) | .[0].id // empty" 2>/dev/null) || old=""
  [ -n "$old" ] || return 0
  note "deleting the previous $name (asset $old)"
  if gh api -X DELETE "repos/$repo/releases/$id/assets/$old" >/dev/null 2>&1; then
    return 0
  fi
  # Deleting one asset of a draft can be refused. Recreating the release is
  # the blunt way that always works: the draft holds nothing else.
  note "the asset could not be deleted - recreating the release"
  gh api -X DELETE "repos/$repo/releases/$id" >/dev/null 2>&1 \
    || { error "could not delete the release $id"; return 1; }
  id=$(create_release 2>&1) || { error "recreating the release failed: $id"; return 1; }
  [ -n "$id" ] || { error "no release id after recreating the release"; return 1; }
  note "new release id: $id"
}

uploaded=0
attempt=1
while [ "$attempt" -le 5 ]; do
  drop_old
  out=$(gh api --method POST \
          "https://uploads.github.com/repos/$repo/releases/$id/assets?name=$name" \
          -H 'Content-Type: application/octet-stream' \
          --input "$apk" --silent 2>&1) && uploaded=1 && break
  error "upload attempt $attempt failed (uploads.github.com, by release id): $out"
  attempt=$((attempt + 1))
  sleep 20
done

if [ "$uploaded" -eq 0 ]; then
  # Second way: the same request with curl, in case gh mangles the body.
  note "retrying with curl"
  attempt=1
  while [ "$attempt" -le 2 ]; do
    out=$(curl -sS -f -X POST \
            -H "Authorization: Bearer $GH_TOKEN" \
            -H 'Content-Type: application/octet-stream' \
            -H 'X-GitHub-Api-Version: 2022-11-28' \
            --data-binary "@$apk" \
            "https://uploads.github.com/repos/$repo/releases/$id/assets?name=$name" 2>&1) \
      && uploaded=1 && break
    error "curl upload attempt $attempt failed: $out"
    attempt=$((attempt + 1))
    sleep 20
  done
fi

if [ "$uploaded" -eq 0 ]; then
  # Third way: the same route on api.github.com. It answers 404 for some
  # tokens, but it is worth one attempt.
  note "retrying with the api.github.com route"
  out=$(gh api --method POST "repos/$repo/releases/$id/assets?name=$name" \
          -H 'Content-Type: application/octet-stream' \
          --input "$apk" --silent 2>&1) && uploaded=1 \
    || error "the api.github.com route failed: $out"
fi

if [ "$uploaded" -ne 1 ]; then
  error "the upload did not go through"
  exit 1
fi

# ── Verify ───────────────────────────────────────────────────────────────────
# The upload answers 201 with the asset, but a stale file of the same name
# would look the same from the outside, so the size is compared.
current=$(gh api "repos/$repo/releases/$id/assets" \
            --jq "map(select(.name == \"$name\")) | .[0].size // 0" 2>/dev/null) || current=0
if [ "$current" != "$size" ]; then
  error "the release carries $name with $current bytes, expected $size"
  exit 1
fi

note '```'
gh api "repos/$repo/releases/$id/assets" \
  --jq '.[] | .name + " | " + (.size | tostring) + " bytes | " + (.digest // "-") + " | " + .browser_download_url'
sha256sum "$apk"
note '```'
note "the APK is in the draft release $tag"
