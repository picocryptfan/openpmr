#!/usr/bin/env bash
# Usage: tools/source-archive.sh REF_MAIN REF_FORK OUTDIR
# Source archives for a release (GPLv3): `git archive` of this repository at REF_MAIN and of the UHSDR
# fork (uhsdr/) at REF_FORK, as OUTDIR/pmr171-open-source-<short>.tar.gz and OUTDIR/pmr171-uhsdr-<short>.tar.gz,
# and OUTDIR/SHA256SUMS for both. OUTDIR must be new or empty and outside every repository (checked after
# symlinks and .. are resolved); on any failure the script removes what it wrote. `git archive` leaves out
# everything gitignored, and the main archive leaves out the internal paths in PRIVATE (a default for the
# owner to confirm: gap D of docs/release-checklist.md). The script still fails if an archive holds a
# top-level vendor/ or swd/ path (tools/swd/ is our own committed tooling and is not that), a PRIVATE
# path, a flash dump, a key or a build output.
set -euo pipefail
unset GIT_DIR GIT_WORK_TREE GIT_CEILING_DIRECTORIES
PRIVATE=(CLAUDE.md STATUS.md OPEN-FIRMWARE-HANDOFF.md .claude docs/briefs docs/reports docs/status-archive.md)
die() { echo "$1" >&2; exit "${2:-2}"; }
[ $# -eq 3 ] || die "usage: $0 REF_MAIN REF_FORK OUTDIR"
ref_main=$1; ref_fork=$2
ROOT=$(cd "$(dirname "$0")/.." && pwd -P)
FORK="$ROOT/uhsdr"
git -C "$ROOT" rev-parse --git-dir >/dev/null 2>&1 || die "not a repository: $ROOT"
git -C "$FORK" rev-parse --git-dir >/dev/null 2>&1 || die "the fork is missing at $FORK"
# The refs first, so a bad one leaves nothing behind; the archives are made from the full hashes.
c_main=$(git -C "$ROOT" rev-parse --verify --quiet --end-of-options "$ref_main^{commit}") \
  || die "no such commit in this repository: $ref_main"
c_fork=$(git -C "$FORK" rev-parse --verify --quiet --end-of-options "$ref_fork^{commit}") \
  || die "no such commit in the fork: $ref_fork"
h_main=$(git -C "$ROOT" rev-parse --short=10 "$c_main")
h_fork=$(git -C "$FORK" rev-parse --short=10 "$c_fork")
a_main="pmr171-open-source-$h_main"
a_fork="pmr171-uhsdr-$h_fork"
# OUTDIR: absolute, symlinks and .. resolved, then checked at its nearest existing folder.
out=$(realpath -m -- "$3")
up=$out; while [ ! -d "$up" ]; do up=$(dirname -- "$up"); done
if git -C "$up" rev-parse --git-dir >/dev/null 2>&1; then die "refused: $out is inside a repository"; fi
made=0; ok=0
if [ -e "$out" ]; then
  [ -d "$out" ] || die "refused: $out is not a folder"
  [ -z "$(ls -A -- "$out")" ] || die "refused: $out is not empty"
fi
cleanup() {
  [ "$ok" = 1 ] && return
  rm -f -- "$out/$a_main.tar.gz" "$out/$a_fork.tar.gz" "$out/SHA256SUMS"
  [ "$made" = 0 ] || rmdir -- "$out" 2>/dev/null || true
}
trap cleanup EXIT
[ -d "$out" ] || { mkdir -p -- "$out"; made=1; }
excl=(); for p in "${PRIVATE[@]}"; do excl+=(":(exclude)$p"); done
(cd "$ROOT" && git archive --format=tar.gz --prefix="$a_main/" -o "$out/$a_main.tar.gz" "$c_main" -- . "${excl[@]}")
git -C "$FORK" archive --format=tar.gz --prefix="$a_fork/" -o "$out/$a_fork.tar.gz" "$c_fork"
bad_any='^[^/]+/(vendor|swd)/|(^|/)(flash_2M\.bin|FW-NEW\.bin|[^/]+\.(elf|hex|dfu|pem|key|p12|pfx))$|(^|/)dump-[^/]*/'
bad_main="^[^/]+/($(printf '%s|' "${PRIVATE[@]}" | sed 's/\./\\./g; s/|$//'))(/|$)"
for f in "$a_main" "$a_fork"; do
  list=$(tar -tzf "$out/$f.tar.gz")
  re=$bad_any; [ "$f" != "$a_main" ] || re="$bad_any|$bad_main"
  n=$(grep -Ec -- "$re" <<<"$list" || true)
  if [ "$n" -ne 0 ]; then
    grep -Em5 -- "$re" <<<"$list" >&2 || true
    die "FAIL: $f.tar.gz holds $n path(s) that must not be given out; archives removed" 1
  fi
done
(cd "$out" && sha256sum -- "$a_main.tar.gz" "$a_fork.tar.gz" > SHA256SUMS)
ok=1
echo "main $ref_main = $h_main, fork $ref_fork = $h_fork"
stat -c '%s %n' -- "$out/$a_main.tar.gz" "$out/$a_fork.tar.gz"
cat -- "$out/SHA256SUMS"
