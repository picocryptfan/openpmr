#!/usr/bin/env bash
# Usage: tools/release-version.sh NAME [SINCE_REF]
# Step 1.2 of docs/release-checklist.md. Sets the release name (1.0-beta1, 1.0-beta1-test.2) in the one
# define PMR171_RELEASE_NAME (uhsdr/mchf-eclipse/drivers/pmr171/pmr171_release.h, inside PMR171_BOARD) and
# adds a CHANGELOG.md entry at the top of this repository: the name, today's UTC day, and the subjects of
# the merge commits since SINCE_REF (a ref that exists in both repositories, normally the last tag; default:
# each repository's last tag, or its root when it has none) in this repository and in the fork, as a list to
# edit by hand. It edits files only: no commit, no tag. Refuses any name of another form, a name already in
# CHANGELOG.md, and a SINCE_REF missing from either repository; on a refusal nothing is written.
set -euo pipefail
unset GIT_DIR GIT_WORK_TREE GIT_CEILING_DIRECTORIES
die() { echo "$1" >&2; exit 2; }
[ $# -ge 1 ] && [ $# -le 2 ] || die "usage: $0 NAME [SINCE_REF]"
name=$1; since=${2:-}
[[ $name =~ ^[0-9]+\.[0-9]+(-(alpha|beta|rc)[0-9]+)?(-test\.[0-9]+)?$ ]] \
  || die "refused: '$name' is not a version name (as in 1.0-beta1 or 1.0-beta1-test.2)"
ROOT=$(cd "$(dirname "$0")/.." && pwd -P)
FORK="$ROOT/uhsdr"
HDR="$FORK/mchf-eclipse/drivers/pmr171/pmr171_release.h"
LOG="$ROOT/CHANGELOG.md"
git -C "$ROOT" rev-parse --git-dir >/dev/null 2>&1 || die "not a repository: $ROOT"
git -C "$FORK" rev-parse --git-dir >/dev/null 2>&1 || die "the fork is missing at $FORK"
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
r_main=$(range "$ROOT"); r_fork=$(range "$FORK")
tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT
list() { local out; out=$(git -C "$1" log --merges --format='- %s' "$2" | sed 's/[[:space:]]*$//'); [ -n "$out" ] && echo "$out" || echo "- (no merge commits)"; }
{
  echo "## $name - $(date -u +%Y-%m-%d)"; echo
  echo "This repository (since ${r_main%..HEAD}):"; list "$ROOT" "$r_main"; echo
  echo "UHSDR fork (since ${r_fork%..HEAD}):"; list "$FORK" "$r_fork"; echo
} > "$tmp/entry"
if [ -e "$LOG" ]; then
  if head -n1 "$LOG" | grep -q '^# '; then { head -n1 "$LOG"; echo; cat "$tmp/entry"; tail -n +2 "$LOG" | sed '1{/^$/d}'; } > "$tmp/log"
  else { cat "$tmp/entry"; cat "$LOG"; } > "$tmp/log"; fi
else { echo "# Changelog"; echo; cat "$tmp/entry"; } > "$tmp/log"; fi
# only the release name's line changes: the header's other lines (the title, the link) stay
[ -r "$HDR" ] && [ "$(grep -c '^#define PMR171_RELEASE_NAME "[^"]*"$' "$HDR")" = 1 ] \
  || die "refused: $HDR needs exactly one PMR171_RELEASE_NAME line"
sed "s|^#define PMR171_RELEASE_NAME \"[^\"]*\"\$|#define PMR171_RELEASE_NAME \"$name\"|" "$HDR" > "$tmp/hdr"
mv "$tmp/hdr" "$HDR"; mv "$tmp/log" "$LOG"
echo "version $name: wrote $HDR and $LOG (no commit, no tag)"
