#!/usr/bin/env bash
# Usage: tools/daily-release.sh [--dry-run] NAME OUTROOT
# The daily routine's D1 and D2 and its notes (docs/release-checklist.md, gap C); it stops before D3 (device
# rows) and D4 (publish), which need the owner's OK, and prints them as not done.
# Refuses (nothing written) unless: NAME has the release-name form (tools/release-version.sh); OUTROOT is
# outside every repository and OUTROOT/NAME does not exist; both repositories (this one and uhsdr/) are clean,
# on a branch, and HEAD equals the branch on origin (read with ls-remote); and build/merge-check.txt ends in
# "result pass" and DONE and its first line names the two HEADs (main short hash third, fork short hash last).
# Then, into OUTROOT/NAME/: tools/toolchain-check.sh, tools/build-twice.sh OUTROOT/NAME, tools/source-archive.sh
# HEAD HEAD OUTROOT/NAME/source, tools/release-files.sh OUTROOT/NAME, and notes.md: the name, today's UTC day,
# both full hashes, and the merge subjects of both repositories since the commits the newest OUTROOT/*/notes.md
# names (none: since each repository's last tag, or its root), each marked "tried on the radio | not tried" for
# the coordinator to fill. A failed step stops the run and says which. --dry-run does the refusal checks and
# prints each step and the notes; it builds and writes nothing. It never tags or pushes.
set -uo pipefail
unset GIT_DIR GIT_WORK_TREE GIT_CEILING_DIRECTORIES
die() { echo "refused: $1" >&2; exit 2; }
dry=0; [ "${1:-}" = --dry-run ] && { dry=1; shift; }
[ $# -eq 2 ] || { echo "usage: $0 [--dry-run] NAME OUTROOT" >&2; exit 2; }
name=$1
[[ $name =~ ^[0-9]+\.[0-9]+(-(alpha|beta|rc)[0-9]+)?(-test\.[0-9]+)?$ ]] || die "bad name: $name"
ROOT=$(cd "$(dirname "$0")/.." && pwd -P); FORK="$ROOT/uhsdr"
outroot=$(realpath -m -- "$2"); out="$outroot/$name"
up=$outroot; while [ ! -d "$up" ]; do up=$(dirname -- "$up"); done
git -C "$up" rev-parse --git-dir >/dev/null 2>&1 && die "$outroot is inside a repository"
[ ! -e "$out" ] || die "$out exists"
for r in "$ROOT" "$FORK"; do
  git -C "$r" rev-parse --git-dir >/dev/null 2>&1 || die "not a repository: $r"
  [ -z "$(git -C "$r" status --porcelain)" ] || die "$r has uncommitted changes (the build would not be the checked commits)"
  b=$(git -C "$r" symbolic-ref --short -q HEAD) || die "$r is on no branch"
  h=$(git -C "$r" rev-parse HEAD)
  rh=$(git -C "$r" ls-remote origin "refs/heads/$b" 2>/dev/null | cut -f1)
  [ "$rh" = "$h" ] || die "$r: HEAD ${h:0:8} is not pushed to origin/$b (${rh:0:8})"
done
mc="$ROOT/build/merge-check.txt"
[ -f "$mc" ] || die "no $mc: run tools/merge-check.sh (checklist 2.1)"
read -r _ _ mshort _ < <(head -n1 "$mc"); fshort=$(head -n1 "$mc" | awk '{print $NF}')
M=$(git -C "$ROOT" rev-parse HEAD); F=$(git -C "$FORK" rev-parse HEAD)
case "$M" in "$mshort"*) ;; *) die "merge check names main ${mshort:-none}, HEAD is ${M:0:8}";; esac
case "$F" in "$fshort"*) ;; *) die "merge check names fork ${fshort:-none}, HEAD is ${F:0:8}";; esac
tail -n2 "$mc" | grep -q '^DONE' || die "merge check is not finished (no DONE)"
tail -n3 "$mc" | grep -qx 'result pass' || die "merge check did not pass: $(grep '^result' "$mc" | tail -n1)"

since() { # repo, key (main|fork): sets RNG, the range for the merge subjects (in this shell, so a refusal stops the run)
  local prev c t; prev=$(ls -t "$outroot"/*/notes.md 2>/dev/null | head -n1)
  if [ -n "$prev" ]; then
    c=$(awk -v k="$2" '$1=="-" && $2==k && $3 ~ /^[0-9a-f]{40}$/ {print $3; exit}' "$prev")
    git -C "$1" rev-parse --verify --quiet --end-of-options "$c^{commit}" >/dev/null \
      || die "$prev names a $2 commit this repository does not have: ${c:-none}"
    RNG="$c..HEAD"; return
  fi
  t=$(git -C "$1" describe --tags --abbrev=0 2>/dev/null) && RNG="$t..HEAD" || RNG=HEAD
}
since "$ROOT" main; RNG_MAIN=$RNG; since "$FORK" fork; RNG_FORK=$RNG
notes() {
  echo "# Daily build $name"; echo; echo "- Name: $name"; echo "- Day (UTC): $(date -u +%Y-%m-%d)"
  echo "- main $M"; echo "- fork $F"; echo
  for k in main fork; do
    r=$ROOT; g=$RNG_MAIN; [ $k = fork ] && { r=$FORK; g=$RNG_FORK; }
    echo "## Merges in $k"
    s=$(git -C "$r" log --merges --format='%s' "$g")
    if [ -z "$s" ]; then echo "- (none)"; else printf '%s\n' "$s" | sed 's/^/- /;s/$/: tried on the radio | not tried/'; fi
    echo
  done
}
steps=("tools/toolchain-check.sh" "tools/build-twice.sh $out" "tools/source-archive.sh HEAD HEAD $out/source" "tools/release-files.sh $out")
if [ $dry = 1 ]; then
  echo "dry run: the checks passed (merge check pass on main ${M:0:8} and fork ${F:0:8}, both pushed, both clean)"
  for s in "${steps[@]}"; do echo "would run: $s"; done
  echo "would write: $out/notes.md"; notes
else
  mkdir -p -- "$out" || exit 1
  cd "$ROOT" || exit 1
  for s in "${steps[@]}"; do
    echo "== $s"
    $s || { echo "daily-release STOPPED at: $s (output in $out)" >&2; exit 1; }
  done
  notes > "$out/notes.md" || { echo "daily-release STOPPED: writing notes.md" >&2; exit 1; }
  echo "== done: $out/FW-NEW.bin (in $out/out/ with the archives and SHA256SUMS), $out/notes.md"
fi
echo "NOT DONE, each needs the owner's OK (docs/release-checklist.md):"
echo "  D3 the no-key-up device rows of groups A and B on that exact file, by hash; each flash needs the OK in the thread"
echo "  D4 push the source, then publish the beta build (FW-NEW.bin, both archives, SHA256SUMS, the notes)"
