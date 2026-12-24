#!/usr/bin/env bash
# Usage: tools/release-version.sh NAME [SINCE_REF]
# Step 1.2 of docs/release-checklist.md (TX Lock's default too: PMR171_TX_LOCK_DEFAULT 1 for a -test.N name, else 0).
#Sets the release name (1.0-beta1, 1.0-beta1-test.2) in the one
# define PMR171_RELEASE_NAME (uhsdr/mchf-eclipse/drivers/pmr171/pmr171_release.h, inside PMR171_BOARD) and
# adds a CHANGELOG.md entry at the top of this repository: the name, today's UTC day, and the subjects of
# the merge commits since SINCE_REF (normally the last tag; default: the last tag, or the root when there is
# none; first parent only, so a branch's own "Merge master into ..." is left out), as a list to edit by
# hand. When the changelog's first section is "## Not released yet", the entry takes its place and keeps its
# text below the list. uhsdr/ is part of this repository (issue #2), so one list covers it.
# It edits files only: no commit, no tag. Refuses any name of another form, a name already in
# CHANGELOG.md, and a SINCE_REF this repository lacks; on a refusal nothing is written.
set -euo pipefail
unset GIT_DIR GIT_WORK_TREE GIT_CEILING_DIRECTORIES
die() { echo "$1" >&2; exit 2; }
[ $# -ge 1 ] && [ $# -le 2 ] || die "usage: $0 NAME [SINCE_REF]"
name=$1; since=${2:-}
[[ $name =~ ^[0-9]+\.[0-9]+(-(alpha|beta|rc)[0-9]+)?(-test\.[0-9]+)?$ ]] \
  || die "refused: '$name' is not a version name (as in 1.0-beta1 or 1.0-beta1-test.2)"
ROOT=$(cd "$(dirname "$0")/.." && pwd -P)
HDR="$ROOT/uhsdr/mchf-eclipse/drivers/pmr171/pmr171_release.h"
LOG="$ROOT/CHANGELOG.md"
git -C "$ROOT" rev-parse --git-dir >/dev/null 2>&1 || die "not a repository: $ROOT"
[ -d "$(dirname "$HDR")" ] || die "missing $(dirname "$HDR")"
if [ -e "$LOG" ] && grep -q -F -x "## $name" <(sed 's/ - .*//' "$LOG"); then die "refused: $name is already in CHANGELOG.md"; fi
range() { # repo -> the range to list
  local repo=$1 base
  if [ -n "$since" ]; then
    git -C "$repo" rev-parse --verify --quiet --end-of-options "$since^{commit}" >/dev/null \
      || die "refused: no such ref in $repo: $since"
    echo "$since..HEAD"; return
  fi
  if base=$(git -C "$repo" describe --tags --abbrev=0 2>/dev/null); then echo "$base..HEAD"; else echo "HEAD"; fi
}
r_main=$(range "$ROOT")
tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT
# --first-parent: the merges onto the release branch (the pull requests), not "Merge master into ..." inside them
list() { local out; out=$(git -C "$1" log --merges --first-parent --format='- %s' "$2" | sed 's/[[:space:]]*$//'); [ -n "$out" ] && echo "$out" || echo "- (no merge commits)"; }
{
  echo "## $name - $(date -u +%Y-%m-%d)"; echo
  echo "This repository (since ${r_main%..HEAD}):"; list "$ROOT" "$r_main"; echo
} > "$tmp/entry"
if [ -e "$LOG" ] && [ "$(grep -m1 '^## ' "$LOG")" = "## Not released yet" ]; then
  # the first section is the changes waiting for a release: the new entry takes its heading and keeps its text
  awk -v e="$tmp/entry" 'skip && /^$/ { skip=0; next } { skip=0 }
    !done && $0 == "## Not released yet" { while ((getline l < e) > 0) print l; done=1; skip=1; next } { print }' \
    "$LOG" > "$tmp/log"
elif [ -e "$LOG" ]; then
  if head -n1 "$LOG" | grep -q '^# '; then { head -n1 "$LOG"; echo; cat "$tmp/entry"; tail -n +2 "$LOG" | sed '1{/^$/d}'; } > "$tmp/log"
  else { cat "$tmp/entry"; cat "$LOG"; } > "$tmp/log"; fi
else { echo "# Changelog"; echo; cat "$tmp/entry"; } > "$tmp/log"; fi
# only the release name's line changes: the header's other lines (the title, the link) stay
[ -r "$HDR" ] && [ "$(grep -c '^#define PMR171_RELEASE_NAME "[^"]*"$' "$HDR")" = 1 ] \
  || die "refused: $HDR needs exactly one PMR171_RELEASE_NAME line"
# TX Lock's default (checklist 1.2): 1 in a tester build (a -test.N name), 0 in every other build
[ "$(grep -c '^#define PMR171_TX_LOCK_DEFAULT [01]\b' "$HDR")" = 1 ] || die "refused: $HDR needs exactly one PMR171_TX_LOCK_DEFAULT 0 or 1 line"
lock=0; [[ $name == *-test.* ]] && lock=1
sed -e "s|^#define PMR171_RELEASE_NAME \"[^\"]*\"\$|#define PMR171_RELEASE_NAME \"$name\"|" \
    -e "s|^#define PMR171_TX_LOCK_DEFAULT [01]\b|#define PMR171_TX_LOCK_DEFAULT $lock|" "$HDR" > "$tmp/hdr"
mv "$tmp/hdr" "$HDR"; mv "$tmp/log" "$LOG"
echo "version $name: wrote $HDR and $LOG (no commit, no tag); PMR171_TX_LOCK_DEFAULT $lock (TX Lock $([ $lock = 1 ] && echo on || echo off) by default): say so in the changelog entry"
