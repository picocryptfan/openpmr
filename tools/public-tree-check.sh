#!/usr/bin/env bash
# Usage: tools/public-tree-check.sh REF_MAIN PUBLIC_DIR
# Step 7.2 of docs/release-checklist.md. Compares PUBLIC_DIR (a checkout of the public repository; its
# top-level .git is ignored) with `git archive REF_MAIN` of this repository minus the PRIVATE paths, which
# are read from tools/source-archive.sh. Lists every file added (in PUBLIC_DIR only), missing (in the
# archive only) or changed (contents differ, or file type differs); exit 0 only when there are none.
set -euo pipefail
unset GIT_DIR GIT_WORK_TREE GIT_CEILING_DIRECTORIES
die() { echo "$1" >&2; exit 2; }
[ $# -eq 2 ] || die "usage: $0 REF_MAIN PUBLIC_DIR"
ROOT=$(cd "$(dirname "$0")/.." && pwd -P)
pub=$(realpath -- "$2" 2>/dev/null) && [ -d "$pub" ] || die "refused: $2 is not a folder"
c=$(git -C "$ROOT" rev-parse --verify --quiet --end-of-options "$1^{commit}") || die "no such commit: $1"
line=$(grep -m1 '^PRIVATE=(' "$ROOT/tools/source-archive.sh") || die "no PRIVATE list in tools/source-archive.sh"
read -r -a PRIVATE <<< "$(printf '%s' "$line" | sed 's/^PRIVATE=(//; s/)$//')"
[ ${#PRIVATE[@]} -gt 0 ] || die "empty PRIVATE list"
excl=(); for p in "${PRIVATE[@]}"; do excl+=(":(exclude)$p"); done
tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT
git -C "$ROOT" archive --format=tar "$c" -- . "${excl[@]}" | tar -x -C "$tmp"
out=$(diff -rq --no-dereference -x .git "$tmp" "$pub" 2>&1 || true)
n=0
while IFS= read -r l; do
  [ -n "$l" ] || continue; n=$((n+1))
  case $l in
    "Only in $tmp"*) l=${l#Only in $tmp}; l=${l/: /\/}; l=${l#/}; n=$((n-1))
      if [ -d "$tmp/$l" ] && [ ! -L "$tmp/$l" ]; then while IFS= read -r f; do n=$((n+1)); echo "missing: $l/$f"; done < <(cd "$tmp/$l" && find . \( -type f -o -type l \) | sed 's|^\./||' | sort)
      else n=$((n+1)); echo "missing: $l"; fi;;
    "Only in $pub"*) l=${l#Only in $pub}; l=${l/: /\/}; l=${l#/}; n=$((n-1))
      if [ -d "$pub/$l" ] && [ ! -L "$pub/$l" ]; then while IFS= read -r f; do n=$((n+1)); echo "added:   $l/$f"; done < <(cd "$pub/$l" && find . \( -type f -o -type l \) | sed 's|^\./||' | sort)
      else n=$((n+1)); echo "added:   $l"; fi;;
    "Files "*" differ") l=${l#Files $tmp/}; echo "changed: ${l%% and *}";;
    *) echo "changed: $l";;
  esac
done <<< "$out"
echo "private paths left out: ${PRIVATE[*]}; differences: $n"
[ "$n" = 0 ]
